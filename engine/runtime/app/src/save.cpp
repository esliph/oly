#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <utility>

#include "conversion.hpp"
#include "oly/app/detail/save_format.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/machine.hpp"
#include "oly/core/assert.hpp"
#include "oly/core/identity.hpp"

namespace oly::app {

  namespace {

    // The descriptors a save writes: each type once, in the order first named, with the structs and enums it names after it.
    class TypeCollector {
     private:
      std::span<const core::TypeDescriptor> table_;
      std::vector<const core::TypeDescriptor*> types_;

     public:
      explicit TypeCollector(std::span<const core::TypeDescriptor> table) noexcept
        : table_(table) {}

      const std::vector<const core::TypeDescriptor*>& types() const noexcept {
        return types_;
      }

      const core::TypeDescriptor& descriptorOf([[maybe_unused]] std::string_view name, core::StableId stableId) const {
        OLY_ASSERT(stableId != core::NoStableId, "save: type={} has no stable id: only schema types are saved", name);

        const core::TypeDescriptor* descriptor = core::findTypeDescriptor(table_, stableId);

        OLY_ASSERT(descriptor != nullptr, "save: type={} is not in the reflection table", name);

        return *descriptor;
      }

      void add(std::string_view name, core::StableId stableId) {
        const core::TypeDescriptor& descriptor = descriptorOf(name, stableId);

        if (std::find(types_.begin(), types_.end(), &descriptor) != types_.end()) {
          return;
        }

        types_.push_back(&descriptor);

        for (const core::FieldDescriptor& field : descriptor.fields) {
          if (field.typeId != core::NoStableId) {
            add(descriptor.qualifiedName, field.typeId);
          }
        }
      }
    };

    // What a handle field is written as: its asset's index in the assets section plus 1, or 0 for a null or stale handle.
    class HandleIndex {
     private:
      std::vector<assets::UntypedHandle> handleOfSlot_;
      std::vector<uint32_t> entryOfSlot_;

     public:
      explicit HandleIndex(const std::vector<assets::LiveAsset>& liveAssets) {
        for (uint32_t index = 0; index < liveAssets.size(); ++index) {
          const assets::UntypedHandle handle = liveAssets[index].handle;

          if (handle.slot >= handleOfSlot_.size()) {
            handleOfSlot_.resize(handle.slot + 1);
            entryOfSlot_.resize(handle.slot + 1, 0);
          }

          handleOfSlot_[handle.slot] = handle;
          entryOfSlot_[handle.slot] = index + 1;
        }
      }

      assets::UntypedHandle saved(assets::UntypedHandle handle) const noexcept {
        const bool live = !handle.isNull() && handle.slot < handleOfSlot_.size() && handleOfSlot_[handle.slot] == handle;
        return live ? assets::UntypedHandle{entryOfSlot_[handle.slot], 0} : assets::UntypedHandle{};
      }
    };

    // Copies the fields of one value and leaves the padding of the destination as it is, so that a destination of zeros keeps
    // zeros there: the bytes of a save do not depend on what the padding of the memory held.
    void copyFields(const core::TypeDescriptor& type, std::span<const core::TypeDescriptor> table, const HandleIndex& handles, const std::byte* source, std::byte* destination) {
      for (const core::FieldDescriptor& field : type.fields) {
        const uint32_t elements = field.arrayLength == 0 ? 1 : field.arrayLength;

        if (field.type == core::FieldType::Struct || field.type == core::FieldType::Enum) {
          const core::TypeDescriptor* nested = core::findTypeDescriptor(table, field.typeId);

          OLY_ASSERT(nested != nullptr, "save: field={} of type={} names a type that is not in the reflection table", field.name, type.qualifiedName);

          for (uint32_t element = 0; element < elements; ++element) {
            const size_t offset = field.offset + static_cast<size_t>(element) * nested->size;

            if (field.type == core::FieldType::Struct) {
              copyFields(*nested, table, handles, source + offset, destination + offset);
            } else {
              std::memcpy(destination + offset, source + offset, nested->size);
            }
          }

          continue;
        }

        if (field.type == core::FieldType::Handle) {
          for (uint32_t element = 0; element < elements; ++element) {
            const size_t offset = field.offset + static_cast<size_t>(element) * sizeof(assets::UntypedHandle);
            assets::UntypedHandle handle;
            std::memcpy(&handle, source + offset, sizeof handle);

            const assets::UntypedHandle saved = handles.saved(handle);

            std::memcpy(destination + offset, &saved, sizeof saved);
          }

          continue;
        }

        std::memcpy(destination + field.offset, source + field.offset, detail::scalarSize(field.type) * elements);
      }
    }

    // One block of `rows` values, in row order, padding zeroed and handles written as indexes.
    void writeBlock(detail::ByteWriter& writer, const core::TypeDescriptor& type, std::span<const core::TypeDescriptor> table, const HandleIndex& handles, const std::byte* source, size_t rows) {
      if (rows == 0) {
        return;
      }

      if (!type.hasPadding && !detail::holdsHandle(type, table)) {
        writer.raw(source, rows * type.size);
        return;
      }

      std::vector<std::byte> block(rows * type.size, std::byte{0});

      for (size_t row = 0; row < rows; ++row) {
        copyFields(type, table, handles, source + row * type.size, block.data() + row * type.size);
      }

      writer.raw(block.data(), block.size());
    }

    void writeType(detail::ByteWriter& writer, const core::TypeDescriptor& type) {
      writer.u64(type.stableId);
      writer.string(type.qualifiedName);
      writer.u8(std::to_underlying(type.kind));
      writer.u32(type.size);
      writer.u32(type.alignment);
      writer.u8(type.hasPadding ? 1 : 0);
      writer.u32(static_cast<uint32_t>(type.fields.size()));

      for (const core::FieldDescriptor& field : type.fields) {
        writer.string(field.name);
        writer.u8(std::to_underlying(field.type));
        writer.u32(field.offset);
        writer.u32(field.arrayLength);
        writer.u64(field.typeId);
      }

      writer.u32(static_cast<uint32_t>(type.enumValues.size()));

      for (const std::string_view value : type.enumValues) {
        writer.string(value);
      }
    }

  }

  void Engine::addCppResource(CppResourceEntry entry) {
    OLY_ASSERT(!inFrame() && !started_, "saveResource: \"{}\" registered after the first frame call", entry.name);
    OLY_ASSERT(!restored_, "saveResource: \"{}\" registered after restore", entry.name);
    OLY_ASSERT(core::findTypeDescriptor(reflection_, entry.stableId) == nullptr, "saveResource: \"{}\" names a schema type", entry.name);

    for ([[maybe_unused]] const CppResourceEntry& other : cppResources_) {
      OLY_ASSERT(other.resource != entry.resource, "saveResource: \"{}\": type {} is already saved as \"{}\"", entry.name, ecs::resourceName(entry.resource), other.name);
      OLY_ASSERT(other.stableId != entry.stableId, "saveResource: \"{}\": the name is already registered", entry.name);
    }

    cppResources_.push_back(std::move(entry));
  }

  std::vector<std::byte> Engine::save() const {
    waitForSimulation();
    OLY_ASSERT(!inFrame(), "save: called inside a frame");
    OLY_ASSERT(reflectionDeclared_, "save: no reflection table declared; setUpGame declares it, or call declareReflection");
    OLY_ASSERT(queues_.pendingNames().empty(), "save: events pending: {}", queues_.pendingNames());
    OLY_ASSERT(scheduler_.pendingCount() == 0, "save: {} scheduled tasks pending; tasks are not saved", scheduler_.pendingCount());

    for ([[maybe_unused]] const MachineId machine : declaredMachines_) {
      OLY_ASSERT(requestedStates_[machine] == NoStateIndex, "save: machine \"{}\" has a state request pending", machineName(Machine{machine}));
    }

    for ([[maybe_unused]] const CppResourceEntry& entry : cppResources_) {
      OLY_ASSERT(world_.tryResourceById(entry.resource) != nullptr, "save: the resource \"{}\" is not in the World", entry.name);
    }

    const ecs::WorldImage image = world_.image();
    constexpr std::string_view clockName = core::Identity<Clock>::qualifiedName;

    TypeCollector collector(reflection_);

    collector.add(clockName, core::stableIdOf(clockName));

    for (const ecs::ArchetypeImage& archetype : image.archetypes) {
      for (const ecs::ComponentId component : archetype.signature) {
        const ecs::TypeInfo& info = ecs::typeInfo(component);

        collector.add(info.name, info.stableId);
      }
    }

    std::vector<ecs::ResourceId> savedResources;

    for (const ecs::ResourceId resource : world_.insertedResources()) {
      const ecs::ResourceInfo& info = ecs::resourceInfo(resource);

      if (info.stableId != core::NoStableId) {
        savedResources.push_back(resource);
        collector.add(info.name, info.stableId);
      }
    }

    detail::ByteWriter writer;

    writer.raw(detail::SaveMagic, sizeof detail::SaveMagic);
    writer.u32(detail::SaveVersion);

    writer.u32(static_cast<uint32_t>(collector.types().size()));

    for (const core::TypeDescriptor* type : collector.types()) {
      writeType(writer, *type);
    }

    writer.u32(static_cast<uint32_t>(image.generations.size()));

    for (const uint32_t generation : image.generations) {
      writer.u32(generation);
    }

    writer.u32(static_cast<uint32_t>(image.freeList.size()));

    for (const uint32_t slot : image.freeList) {
      writer.u32(slot);
    }

    const uint8_t paused = pauseRequest_.requested() ? 1 : 0;

    std::byte clockBytes[sizeof(Clock)] = {};
    std::memcpy(clockBytes + offsetof(Clock, steps), &steps_, sizeof steps_);
    std::memcpy(clockBytes + offsetof(Clock, accumulator), &accumulator_, sizeof accumulator_);
    std::memcpy(clockBytes + offsetof(Clock, paused), &paused, sizeof paused);

    writer.raw(clockBytes, sizeof clockBytes);

    std::vector<State> activeStates;

    for (const MachineId machine : declaredMachines_) {
      if (machineStates_.current[machine] != NoStateIndex) {
        activeStates.push_back(State{machine, machineStates_.current[machine]});
      }
    }

    writer.u32(static_cast<uint32_t>(activeStates.size()));

    for (const State state : activeStates) {
      const std::string_view machine = machineName(Machine{state.machine});
      const std::string_view current = stateName(state);

      writer.u64(core::stableIdOf(machine));
      writer.u64(core::stableIdOf(current));
      writer.string(machine);
      writer.string(current);
    }

    const std::vector<assets::LiveAsset> liveAssets = assets_->liveAssets();
    const HandleIndex handles(liveAssets);

    writer.u32(static_cast<uint32_t>(liveAssets.size()));

    for (const assets::LiveAsset& asset : liveAssets) {
      writer.u64(asset.type);
      writer.string(asset.path);
      writer.u32(asset.ownerLeases);
    }

    writer.u32(static_cast<uint32_t>(savedResources.size()));

    for (const ecs::ResourceId resource : savedResources) {
      const ecs::ResourceInfo& info = ecs::resourceInfo(resource);

      writer.u64(info.stableId);
      writer.u32(info.size);

      const core::TypeDescriptor& type = collector.descriptorOf(info.name, info.stableId);
      const std::byte* value = static_cast<const std::byte*>(world_.tryResourceById(resource));

      writeBlock(writer, type, reflection_, handles, value, 1);
    }

    writer.u32(static_cast<uint32_t>(cppResources_.size()));

    for (const CppResourceEntry& entry : cppResources_) {
      std::vector<std::byte> bytes;
      entry.write(world_.tryResourceById(entry.resource), bytes);

      OLY_ASSERT(std::in_range<uint32_t>(bytes.size()), "save: the resource \"{}\" wrote {} bytes, more than the {} a save holds for one", entry.name, bytes.size(), std::numeric_limits<uint32_t>::max());

      writer.u64(entry.stableId);
      writer.string(entry.name);
      writer.u32(static_cast<uint32_t>(bytes.size()));
      writer.raw(bytes.data(), bytes.size());
    }

    writer.u64(image.collections);

    std::vector<uint32_t> freeArchetypeIds;
    size_t nextLive = 0;

    for (uint32_t slot = 0; slot < image.archetypeSlots; ++slot) {
      if (nextLive < image.archetypes.size() && image.archetypes[nextLive].id == slot) {
        ++nextLive;
      } else {
        freeArchetypeIds.push_back(slot);
      }
    }

    writer.u32(static_cast<uint32_t>(freeArchetypeIds.size()));

    for (const uint32_t freeId : freeArchetypeIds) {
      writer.u32(freeId);
    }

    writer.u32(static_cast<uint32_t>(image.archetypes.size()));

    for (const ecs::ArchetypeImage& archetype : image.archetypes) {
      writer.u32(archetype.id);
      writer.u64(archetype.entities.empty() ? archetype.emptySince : 0);
      writer.u32(static_cast<uint32_t>(archetype.signature.size()));

      for (const ecs::ComponentId component : archetype.signature) {
        writer.u64(ecs::typeInfo(component).stableId);
      }

      writer.u32(static_cast<uint32_t>(archetype.entities.size()));

      for (const ecs::Entity entity : archetype.entities) {
        writer.u32(entity.index);
        writer.u32(entity.generation);
      }

      for (const ecs::ColumnImage& column : archetype.columns) {
        const ecs::TypeInfo& info = ecs::typeInfo(column.component);
        const core::TypeDescriptor& type = collector.descriptorOf(info.name, info.stableId);

        writeBlock(writer, type, reflection_, handles, column.data, archetype.entities.size());
      }
    }

    return writer.take();
  }

}
