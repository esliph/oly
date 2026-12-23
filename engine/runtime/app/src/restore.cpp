#include <algorithm>
#include <cmath>
#include <cstring>
#include <expected>
#include <memory>
#include <optional>
#include <ranges>
#include <unordered_map>

#include "conversion.hpp"
#include "oly/app/detail/save_format.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/machine.hpp"
#include "oly/core/assert.hpp"

namespace oly::app {

  namespace {

    uint32_t g_convertedColumns = 0;

    // What a saved type becomes here: known with a local id, converted when its layout differs, and absent when this build does
    // not know it.
    struct TypeStatus {
      std::optional<ecs::ComponentId> component;
      std::optional<ecs::ResourceId> resource;
      std::unique_ptr<detail::TypeConversion> conversion;
    };

    // The saved archetypes that map to one signature in this build.
    struct MergedArchetype {
      std::vector<ecs::ComponentId> signature;
      std::vector<size_t> sources;
      uint32_t rowCount = 0;
    };

    struct SignatureHash {
      static size_t operator()(const std::vector<ecs::ComponentId>& signature) noexcept {
        size_t hash = signature.size();

        for (const ecs::ComponentId component : signature) {
          hash ^= std::hash<ecs::ComponentId>{}(component) + 0x9e3779b97f4a7c15ULL + (hash << 6) + (hash >> 2);
        }

        return hash;
      }
    };

    // A converted block whose handles still hold indexes into the save's assets.
    struct HandleBlock {
      const detail::TypeConversion* conversion;
      std::byte* values;
      size_t rows;
    };

    struct RestorePlan {
      detail::ConversionNotes notes;
      std::vector<std::string> droppedTypes;
      std::unordered_map<core::StableId, TypeStatus> statuses;
      std::vector<std::vector<std::byte>> buffers; // what the image and the resources point into besides the save
      std::vector<std::pair<ecs::ResourceId, std::span<const std::byte>>> resources;
      std::vector<std::vector<ecs::Entity>> entities;
      std::vector<HandleBlock> handleBlocks;
      ecs::WorldImage image;
      uint32_t convertedColumns = 0;
    };

    // A refusal reports nothing else: what was dropped or started up to there did not happen.
    LoadReport refused(std::string refusal) {
      LoadReport report;
      report.refusal = std::move(refusal);

      return report;
    }

    std::string kindName(core::DescriptorKind kind) {
      switch (kind) {
        case core::DescriptorKind::Component:
          return "component";
        case core::DescriptorKind::Tag:
          return "tag";
        case core::DescriptorKind::Event:
          return "event";
        case core::DescriptorKind::Struct:
          return "struct";
        case core::DescriptorKind::Enum:
          return "enum";
        case core::DescriptorKind::Resource:
          return "resource";
        case core::DescriptorKind::Asset:
          return "asset";
      }

      return "type";
    }

    // Each step returns the refusal, or an empty string when it went through.
    std::string planTypes(const detail::SaveReader& reader, std::span<const core::TypeDescriptor> reflection, RestorePlan& plan) {
      for (const detail::SavedType& type : reader.types()) {
        const bool isRestored = type.kind == core::DescriptorKind::Component || type.kind == core::DescriptorKind::Tag || type.kind == core::DescriptorKind::Resource;

        if (!isRestored) {
          continue;
        }

        const core::TypeDescriptor* local = core::findTypeDescriptor(reflection, type.stableId);

        if (local == nullptr) {
          plan.droppedTypes.push_back(type.qualifiedName);
          continue;
        }

        if (local->kind != type.kind) {
          return "the type " + type.qualifiedName + " is a " + kindName(type.kind) + " in the save and a " + kindName(local->kind) + " in this build";
        }

        TypeStatus status;

        if (type.kind == core::DescriptorKind::Resource) {
          status.resource = ecs::findResourceId(type.stableId);

          const bool loadsFromBytes = !status.resource || (ecs::resourceInfo(*status.resource).trivial && ecs::resourceInfo(*status.resource).size == local->size);

          if (!loadsFromBytes) {
            return "the resource " + type.qualifiedName + " cannot be loaded from bytes in this build";
          }
        } else {
          status.component = ecs::findComponentId(type.stableId);

          if (status.component && !ecs::typeInfo(*status.component).trivial) {
            return "the component " + type.qualifiedName + " is not trivially copyable in this build";
          }

          const bool hasSchemaSize = !status.component || type.kind != core::DescriptorKind::Component || ecs::typeInfo(*status.component).size == local->size;

          if (!hasSchemaSize) {
            return "the component " + type.qualifiedName + " does not have the size of its schema type in this build";
          }
        }

        if (!status.component && !status.resource) {
          plan.droppedTypes.push_back(type.qualifiedName);
          continue;
        }

        // A handle is rewritten even when the layout matches: its bytes name a slot of the saving process.
        if (!detail::typesMatch(type, *local, reader, reflection) || detail::holdsHandle(*local, reflection)) {
          std::expected<std::unique_ptr<detail::TypeConversion>, std::string> conversion = detail::TypeConversion::plan(reader, type, *local, reflection, type.qualifiedName, plan.notes);

          if (!conversion) {
            return std::move(conversion.error());
          }

          status.conversion = std::move(*conversion);
        }

        plan.statuses.emplace(type.stableId, std::move(status));
      }

      return {};
    }

    std::string prepareResources(const detail::SaveReader& reader, RestorePlan& plan) {
      for (const detail::SavedResource& saved : reader.resources()) {
        const auto found = plan.statuses.find(saved.stableId);

        if (found == plan.statuses.end()) {
          continue;
        }

        const TypeStatus& status = found->second;

        if (status.conversion == nullptr) {
          plan.resources.emplace_back(*status.resource, saved.bytes);
          continue;
        }

        plan.buffers.emplace_back(ecs::resourceInfo(*status.resource).size, std::byte{0});

        std::expected<void, std::string> converted = status.conversion->convert(saved.bytes.data(), 1, plan.buffers.back().data());

        if (!converted) {
          return std::move(converted.error());
        }

        if (status.conversion->holdsHandle()) {
          plan.handleBlocks.push_back(HandleBlock{status.conversion.get(), plan.buffers.back().data(), 1});
        }

        plan.resources.emplace_back(*status.resource, plan.buffers.back());
      }

      return {};
    }

    std::vector<MergedArchetype> mergeArchetypes(const detail::SaveReader& reader, const RestorePlan& plan) {
      std::vector<MergedArchetype> merged;
      std::unordered_map<std::vector<ecs::ComponentId>, size_t, SignatureHash> mergedBySignature;

      for (size_t index = 0; index < reader.archetypes().size(); ++index) {
        std::vector<ecs::ComponentId> signature;

        for (const core::StableId stableId : reader.archetypes()[index].signature) {
          const auto found = plan.statuses.find(stableId);

          if (found != plan.statuses.end()) {
            signature.push_back(*found->second.component);
          }
        }

        std::sort(signature.begin(), signature.end());

        const auto [slot, isNew] = mergedBySignature.try_emplace(signature, merged.size());

        if (isNew) {
          merged.push_back(MergedArchetype{signature, {}, 0});
        }

        MergedArchetype& target = merged[slot->second];

        target.sources.push_back(index);
        target.rowCount += reader.archetypes()[index].rowCount;
      }

      return merged;
    }

    // The block of each data component of each saved archetype, by the component's stable id.
    std::vector<std::unordered_map<core::StableId, const std::byte*>> columnBlocks(const detail::SaveReader& reader) {
      std::vector<std::unordered_map<core::StableId, const std::byte*>> blocks(reader.archetypes().size());

      for (size_t index = 0; index < reader.archetypes().size(); ++index) {
        const detail::SavedArchetype& saved = reader.archetypes()[index];
        size_t nextColumn = 0;

        for (const core::StableId stableId : saved.signature) {
          if (reader.findType(stableId)->kind == core::DescriptorKind::Component) {
            blocks[index].emplace(stableId, saved.columns[nextColumn++].data());
          }
        }
      }

      return blocks;
    }

    std::string buildImage(const detail::SaveReader& reader, const std::vector<MergedArchetype>& merged, RestorePlan& plan) {
      static_assert(sizeof(ecs::Entity) == 2 * sizeof(uint32_t), "the save writes an entity as its index and its generation");

      plan.image.generations = reader.generations();
      plan.image.freeList = reader.freeList();

      const bool keepsIds = merged.size() == reader.archetypes().size();

      plan.image.archetypeSlots = keepsIds ? reader.archetypeSlots() : static_cast<uint32_t>(merged.size());
      plan.image.collections = keepsIds ? reader.collections() : 0;
      plan.entities.resize(merged.size());

      const std::vector<std::unordered_map<core::StableId, const std::byte*>> blocks = columnBlocks(reader);

      for (size_t index = 0; index < merged.size(); ++index) {
        const MergedArchetype& archetype = merged[index];

        plan.entities[index].resize(archetype.rowCount);

        size_t rowOffset = 0;

        for (const size_t source : archetype.sources) {
          const detail::SavedArchetype& saved = reader.archetypes()[source];

          if (saved.rowCount != 0) {
            std::memcpy(plan.entities[index].data() + rowOffset, saved.entities.data(), saved.entities.size());
          }

          rowOffset += saved.rowCount;
        }

        const detail::SavedArchetype& firstSource = reader.archetypes()[archetype.sources.front()];

        ecs::ArchetypeImage output;
        output.id = keepsIds ? firstSource.id : static_cast<uint32_t>(index);
        output.emptySince = keepsIds ? firstSource.emptySince : 0;
        output.signature = archetype.signature;
        output.entities = plan.entities[index];

        for (const ecs::ComponentId component : archetype.signature) {
          const ecs::TypeInfo& info = ecs::typeInfo(component);

          if (info.tag) {
            continue;
          }

          const TypeStatus& status = plan.statuses.at(info.stableId);

          if (archetype.sources.size() == 1 && status.conversion == nullptr) {
            output.columns.push_back(ecs::ColumnImage{component, blocks[archetype.sources.front()].at(info.stableId)});
            continue;
          }

          std::vector<std::byte>& buffer = plan.buffers.emplace_back(static_cast<size_t>(archetype.rowCount) * info.size, std::byte{0});
          size_t destinationRow = 0;

          for (const size_t source : archetype.sources) {
            const uint32_t rows = reader.archetypes()[source].rowCount;
            const std::byte* block = blocks[source].at(info.stableId);

            if (status.conversion == nullptr) {
              if (rows != 0) {
                std::memcpy(buffer.data() + destinationRow * info.size, block, static_cast<size_t>(rows) * info.size);
              }
            } else if (std::expected<void, std::string> converted = status.conversion->convert(block, rows, buffer.data() + destinationRow * info.size); !converted) {
              return std::move(converted.error());
            }

            destinationRow += rows;
          }

          if (status.conversion != nullptr && status.conversion->holdsHandle()) {
            plan.handleBlocks.push_back(HandleBlock{status.conversion.get(), buffer.data(), archetype.rowCount});
          }

          plan.convertedColumns += status.conversion != nullptr ? 1 : 0;
          output.columns.push_back(ecs::ColumnImage{component, buffer.data()});
        }

        plan.image.archetypes.push_back(std::move(output));
      }

      return {};
    }

    // Loads the save's assets again with their owner leases and points every handle of the converted blocks at them. Runs after
    // every refusal, since the loads cannot be taken back.
    std::vector<std::string> restoreAssets(const detail::SaveReader& reader, RestorePlan& plan, assets::AssetServer& server) {
      std::vector<std::string> failedAssets;

      if (reader.assets().empty()) {
        return failedAssets;
      }

      std::vector<std::expected<assets::UntypedHandle, std::string>> restored;
      restored.reserve(reader.assets().size());

      for (const detail::SavedAsset& asset : reader.assets()) {
        restored.push_back(server.restoreAsset(asset.type, asset.path, asset.ownerLeases));
      }

      server.waitForLoads();

      std::vector<assets::UntypedHandle> handles;
      handles.reserve(restored.size());

      for (const auto& [asset, handle] : std::views::zip(reader.assets(), restored)) {
        if (!handle) {
          failedAssets.push_back(asset.path + ": " + handle.error());
        } else if (server.state(*handle) == assets::LoadState::Failed) {
          failedAssets.push_back(asset.path + ": " + std::string(server.error(*handle)));
        }

        handles.push_back(handle.value_or(assets::UntypedHandle{}));
      }

      for (const HandleBlock& block : plan.handleBlocks) {
        block.conversion->rewriteHandles(block.values, block.rows, handles);
      }

      return failedAssets;
    }

  }

  uint32_t detail::lastConvertedColumnCount() noexcept {
    return g_convertedColumns;
  }

  LoadReport Engine::restore(std::span<const std::byte> bytes) {
    OLY_ASSERT(!inFrame() && !started_, "restore: called after the first frame call");
    OLY_ASSERT(!restored_, "restore: the Engine was already restored");
    OLY_ASSERT(reflectionDeclared_, "restore: no reflection table declared; setUpGame declares it, or call declareReflection");
    OLY_ASSERT(world_.slotCount() == 0, "restore: the World already held an entity");

    for ([[maybe_unused]] const CppResourceEntry& entry : cppResources_) {
      OLY_ASSERT(world_.tryResourceById(entry.resource) != nullptr, "restore: the resource \"{}\" is not in the World", entry.name);
    }

    g_convertedColumns = 0;

    const detail::SaveReader reader(bytes);

    if (!reader.ok()) {
      return refused(reader.refusal());
    }

    const Clock clock = reader.clock();
    const bool isClockValid = std::isfinite(clock.accumulator) && clock.accumulator >= 0.0 && clock.paused <= 1;

    if (!isClockValid) {
      return refused("the clock of the save is not valid");
    }

    RestorePlan plan;

    if (std::string refusal = planTypes(reader, reflection_, plan); !refusal.empty()) {
      return refused(std::move(refusal));
    }

    LoadReport report;
    std::vector<std::pair<MachineId, uint32_t>> machines;

    if (std::string refusal = mapSavedMachines(reader, machines, report.droppedMachines); !refusal.empty()) {
      return refused(std::move(refusal));
    }

    if (std::string refusal = prepareResources(reader, plan); !refusal.empty()) {
      return refused(std::move(refusal));
    }

    const std::vector<MergedArchetype> merged = mergeArchetypes(reader, plan);

    if (std::string refusal = buildImage(reader, merged, plan); !refusal.empty()) {
      return refused(std::move(refusal));
    }

    std::vector<ReadCppResource> readResources;

    if (std::string refusal = readCppResources(reader, readResources, plan.droppedTypes); !refusal.empty()) {
      return refused(std::move(refusal));
    }

    report.failedAssets = restoreAssets(reader, plan, *assets_);
    world_.restore(plan.image);

    for (const auto& [resource, resourceBytes] : plan.resources) {
      world_.restoreResource(resource, resourceBytes);
    }

    for (const ReadCppResource& resource : readResources) {
      resource.entry->assign(world_.tryResourceById(resource.entry->resource), resource.value.get());
    }

    g_convertedColumns = plan.convertedColumns;
    steps_ = clock.steps;
    accumulator_ = clock.accumulator;

    if (clock.paused != 0) {
      pauseRequest_.pause();
    } else {
      pauseRequest_.resume();
    }

    hasLastTime_ = false;
    applySavedMachines(machines, report.startedMachines);

    report.droppedTypes = std::move(plan.droppedTypes);
    report.droppedFields = std::move(plan.notes.droppedFields);
    report.zeroedFields = std::move(plan.notes.zeroedFields);

    actions_.releaseAll();
    restored_ = true;

    return report;
  }

  std::string Engine::readCppResources(const detail::SaveReader& reader, std::vector<ReadCppResource>& readResources, std::vector<std::string>& droppedTypes) const {
    for (const detail::SavedCppResource& saved : reader.cppResources()) {
      const auto entry = std::ranges::find(cppResources_, saved.stableId, &CppResourceEntry::stableId);

      if (entry == cppResources_.end()) {
        droppedTypes.push_back(saved.qualifiedName);
        continue;
      }

      std::expected<std::shared_ptr<void>, std::string> value = entry->read(saved.bytes);

      if (!value) {
        return "the C++ resource " + saved.qualifiedName + " of the save cannot be read: " + value.error();
      }

      readResources.push_back(ReadCppResource{&*entry, std::move(*value)});
    }

    return {};
  }

  std::string Engine::mapSavedMachines(const detail::SaveReader& reader, std::vector<std::pair<MachineId, uint32_t>>& machines, std::vector<std::string>& droppedMachines) const {
    for (const detail::SavedMachine& saved : reader.machines()) {
      const std::optional<Machine> machine = findMachine(saved.machine);

      const bool isDeclared = machine && machine->id < machines_.size() && machines_[machine->id].declared;

      if (!isDeclared) {
        droppedMachines.push_back(saved.machineName);
        continue;
      }

      const std::optional<State> state = findState(saved.state);

      if (!state || state->machine != machine->id) {
        return "the saved state " + saved.stateName + " of the machine " + saved.machineName + " no longer exists";
      }

      machines.emplace_back(machine->id, state->index);
    }

    std::vector<uint32_t> savedStates(machines_.size(), NoStateIndex);

    for (const auto& [machine, state] : machines) {
      savedStates[machine] = state;
    }

    for (const auto& [machine, state] : machines) {
      const std::vector<State>& bindings = machines_[machine].bindings;
      const bool parentInBoundState = bindings.empty() || std::any_of(bindings.begin(), bindings.end(), [&savedStates](const State& binding) { return savedStates[binding.machine] == binding.index; });

      if (!parentInBoundState) {
        return "the saved machine " + std::string(machineName(Machine{machine})) + " is bound under a state that its parent machine is not in";
      }
    }

    return {};
  }

  void Engine::applySavedMachines(const std::vector<std::pair<MachineId, uint32_t>>& machines, std::vector<std::string>& startedMachines) {
    // What each machine will be once the first frame has started the roots. The machines bound under one that restore set are set here,
    // with no hook; those under a root that starts later are entered by that start.
    std::vector<uint32_t> target(machines_.size(), NoStateIndex);

    for (const auto& [machine, state] : machines) {
      machineStates_.current[machine] = state;
      target[machine] = state;
    }

    for (bool changed = true; changed;) {
      changed = false;

      for (const MachineId id : declaredMachines_) {
        if (target[id] != NoStateIndex) {
          continue;
        }

        const std::vector<State>& bindings = machines_[id].bindings;
        bool starts = bindings.empty();
        bool startsNow = false;

        for (const State& binding : bindings) {
          if (target[binding.machine] == binding.index) {
            starts = true;
            startsNow = machineStates_.current[binding.machine] == binding.index;

            break;
          }
        }

        if (!starts) {
          continue;
        }

        target[id] = 0;
        changed = true;
        startedMachines.emplace_back(machineName(Machine{id}));

        if (startsNow) {
          machineStates_.current[id] = 0;
        }
      }
    }
  }

}
