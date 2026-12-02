#include <algorithm>
#include <cmath>
#include <cstring>

#include "oly/app/detail/save_format.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/machine.hpp"
#include "oly/core/assert.hpp"

namespace oly::app {
  namespace {
    constexpr std::string_view NeedsTolerantLoad = "the save comes from another build and needs the tolerant load";

    // Equal field for field: kind, size, alignment, field names, types, offsets and lengths, enum value names in order, and the
    // structs and enums the fields name, by stable id, recursively.
    bool matches(const detail::SavedType& saved, const core::TypeDescriptor& local, const detail::SaveReader& reader, std::span<const core::TypeDescriptor> table) {
      if (saved.kind != local.kind || saved.size != local.size || saved.alignment != local.alignment || saved.fields.size() != local.fields.size() || saved.enumValues.size() != local.enumValues.size()) {
        return false;
      }

      for (size_t index = 0; index < saved.enumValues.size(); ++index) {
        if (saved.enumValues[index] != local.enumValues[index]) {
          return false;
        }
      }

      for (size_t index = 0; index < saved.fields.size(); ++index) {
        const detail::SavedField& savedField = saved.fields[index];
        const core::FieldDescriptor& localField = local.fields[index];

        if (savedField.name != localField.name || savedField.type != localField.type || savedField.offset != localField.offset || savedField.arrayLength != localField.arrayLength || savedField.typeId != localField.typeId) {
          return false;
        }

        if (savedField.typeId == core::NoStableId) {
          continue;
        }

        const detail::SavedType* savedNested = reader.findType(savedField.typeId);
        const core::TypeDescriptor* localNested = core::findTypeDescriptor(table, savedField.typeId);

        if (savedNested == nullptr || localNested == nullptr || !matches(*savedNested, *localNested, reader, table)) {
          return false;
        }
      }

      return true;
    }
  }

  LoadReport Engine::restore(std::span<const std::byte> bytes) {
    OLY_ASSERT(!inFrame_ && !started_, "restore: called after the first frame call");
    OLY_ASSERT(!restored_, "restore: the Engine was already restored");
    OLY_ASSERT(reflectionDeclared_, "restore: no reflection table declared; setUpGame declares it, or call declareReflection");
    OLY_ASSERT(world_.slotCount() == 0, "restore: the World already held an entity");

    LoadReport report;
    const detail::SaveReader reader(bytes);

    if (!reader.ok()) {
      report.refusal = reader.refusal();
      return report;
    }

    for (const detail::SavedType& type : reader.types()) {
      const core::TypeDescriptor* local = core::findTypeDescriptor(reflection_, type.stableId);

      if (local == nullptr || !matches(type, *local, reader, reflection_)) {
        report.refusal = std::string(NeedsTolerantLoad) + ": " + type.qualifiedName;
        return report;
      }
    }

    const Clock clock = reader.clock();

    if (!std::isfinite(clock.accumulator) || clock.accumulator < 0.0 || clock.paused > 1) {
      report.refusal = "the clock of the save is not valid";
      return report;
    }

    std::vector<std::pair<MachineId, uint32_t>> machines;

    for (const detail::SavedMachine& saved : reader.machines()) {
      const std::optional<Machine> machine = findMachine(saved.machine);
      const std::optional<State> state = findState(saved.state);

      if (!machine || !state || state->machine != machine->id || machine->id >= machines_.size() || !machines_[machine->id].declared) {
        report.refusal = std::string(NeedsTolerantLoad) + ": a machine of the save is not declared here";
        return report;
      }

      machines.emplace_back(machine->id, state->index);
    }

    std::vector<std::pair<ecs::ResourceId, std::span<const std::byte>>> resources;

    for (const detail::SavedResource& saved : reader.resources()) {
      const std::optional<ecs::ResourceId> resource = ecs::findResourceId(saved.stableId);

      if (!resource || ecs::resourceInfo(*resource).size != saved.bytes.size() || !ecs::resourceInfo(*resource).trivial) {
        report.refusal = std::string(NeedsTolerantLoad) + ": " + reader.findType(saved.stableId)->qualifiedName;
        return report;
      }

      resources.emplace_back(*resource, saved.bytes);
    }

    struct Column {
      ecs::ComponentId component;
      const std::byte* data; // null for a tag
    };

    ecs::WorldImage image;
    image.generations = reader.generations();
    image.freeList = reader.freeList();
    std::vector<std::vector<ecs::Entity>> entities(reader.archetypes().size());
    static_assert(sizeof(ecs::Entity) == 2 * sizeof(uint32_t), "the save writes an entity as its index and its generation");

    for (size_t index = 0; index < reader.archetypes().size(); ++index) {
      const detail::SavedArchetype& saved = reader.archetypes()[index];
      std::vector<Column> columns;
      size_t nextColumn = 0;

      for (const core::StableId stableId : saved.signature) {
        const std::optional<ecs::ComponentId> component = ecs::findComponentId(stableId);

        if (!component || !ecs::typeInfo(*component).trivial) {
          report.refusal = std::string(NeedsTolerantLoad) + ": " + reader.findType(stableId)->qualifiedName;
          return report;
        }

        const bool tag = ecs::typeInfo(*component).tag;
        columns.push_back(Column{*component, tag ? nullptr : saved.columns[nextColumn++].data()});
      }

      std::sort(columns.begin(), columns.end(), [](const Column& first, const Column& second) { return first.component < second.component; });

      entities[index].resize(saved.rowCount);

      if (saved.rowCount != 0) {
        std::memcpy(entities[index].data(), saved.entities.data(), saved.entities.size());
      }

      ecs::ArchetypeImage archetype;
      archetype.entities = entities[index];

      for (const Column& column : columns) {
        archetype.signature.push_back(column.component);

        if (!ecs::typeInfo(column.component).tag) {
          archetype.columns.push_back(ecs::ColumnImage{column.component, column.data});
        }
      }

      image.archetypes.push_back(std::move(archetype));
    }

    world_.restore(image);

    for (const auto& [resource, resourceBytes] : resources) {
      world_.restoreResource(resource, resourceBytes);
    }

    steps_ = clock.steps;
    accumulator_ = clock.accumulator;

    if (clock.paused != 0) {
      pauseRequest_.pause();
    } else {
      pauseRequest_.resume();
    }

    hasLastTime_ = false;

    for (const auto& [machine, state] : machines) {
      machineStates_.current[machine] = state;
    }

    actions_.releaseAll();
    restored_ = true;

    return report;
  }
}
