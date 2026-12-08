#include <algorithm>
#include <cstddef>
#include <cstring>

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
        OLY_ASSERT(stableId != core::NoStableId, "save: type=%.*s has no stable id: only schema types are saved", static_cast<int>(name.size()), name.data());
        const core::TypeDescriptor* descriptor = core::findTypeDescriptor(table_, stableId);
        OLY_ASSERT(descriptor != nullptr, "save: type=%.*s is not in the reflection table", static_cast<int>(name.size()), name.data());

        return *descriptor;
      }

      void add(std::string_view name, core::StableId stableId) {
        const core::TypeDescriptor& descriptor = descriptorOf(name, stableId);

        if (std::find(types_.begin(), types_.end(), &descriptor) != types_.end()) {
          return;
        }

        types_.push_back(&descriptor);

        for (const core::FieldDescriptor& field : descriptor.fields) {
          // Format 2 holds bytes, and a handle's bytes name a slot of this process only.
          OLY_ASSERT(field.type != core::FieldType::Handle, "save: field=%.*s of type=%.*s is an asset handle, which save format 2 cannot hold", static_cast<int>(field.name.size()), field.name.data(), static_cast<int>(descriptor.qualifiedName.size()), descriptor.qualifiedName.data());

          // With asserts off, the save still leaves the asset out of its type table: the reader refuses the field instead.
          if (field.typeId != core::NoStableId && field.type != core::FieldType::Handle) {
            add(descriptor.qualifiedName, field.typeId);
          }
        }
      }
    };

    // Copies the fields of one value and leaves the padding of the destination as it is, so that a destination of zeros keeps
    // zeros there: the bytes of a save do not depend on what the padding of the memory held.
    void copyFields(const core::TypeDescriptor& type, std::span<const core::TypeDescriptor> table, const std::byte* source, std::byte* destination) {
      for (const core::FieldDescriptor& field : type.fields) {
        const uint32_t elements = field.arrayLength == 0 ? 1 : field.arrayLength;

        if (field.type == core::FieldType::Struct || field.type == core::FieldType::Enum) {
          const core::TypeDescriptor* nested = core::findTypeDescriptor(table, field.typeId);
          OLY_ASSERT(nested != nullptr, "save: field=%.*s of type=%.*s names a type that is not in the reflection table", static_cast<int>(field.name.size()), field.name.data(), static_cast<int>(type.qualifiedName.size()), type.qualifiedName.data());

          for (uint32_t element = 0; element < elements; ++element) {
            const size_t offset = field.offset + static_cast<size_t>(element) * nested->size;

            if (field.type == core::FieldType::Struct) {
              copyFields(*nested, table, source + offset, destination + offset);
            } else {
              std::memcpy(destination + offset, source + offset, nested->size);
            }
          }

          continue;
        }

        std::memcpy(destination + field.offset, source + field.offset, detail::scalarSize(field.type) * elements);
      }
    }

    // One block of `rows` values, in row order, padding zeroed.
    void writeBlock(detail::ByteWriter& writer, const core::TypeDescriptor& type, std::span<const core::TypeDescriptor> table, const std::byte* source, size_t rows) {
      if (rows == 0) {
        return;
      }

      if (!type.hasPadding) {
        writer.raw(source, rows * type.size);
        return;
      }

      std::vector<std::byte> block(rows * type.size, std::byte{0});

      for (size_t row = 0; row < rows; ++row) {
        copyFields(type, table, source + row * type.size, block.data() + row * type.size);
      }

      writer.raw(block.data(), block.size());
    }

    void writeType(detail::ByteWriter& writer, const core::TypeDescriptor& type) {
      writer.u64(type.stableId);
      writer.string(type.qualifiedName);
      writer.u8(static_cast<uint8_t>(type.kind));
      writer.u32(type.size);
      writer.u32(type.alignment);
      writer.u8(type.hasPadding ? 1 : 0);
      writer.u32(static_cast<uint32_t>(type.fields.size()));

      for (const core::FieldDescriptor& field : type.fields) {
        writer.string(field.name);
        writer.u8(static_cast<uint8_t>(field.type));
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

  std::vector<std::byte> Engine::save() const {
    OLY_ASSERT(!inFrame_, "save: called inside a frame");
    OLY_ASSERT(reflectionDeclared_, "save: no reflection table declared; setUpGame declares it, or call declareReflection");
    OLY_ASSERT(queues_.pendingNames().empty(), "save: events pending: %s", queues_.pendingNames().c_str());
    OLY_ASSERT(scheduler_.pendingCount() == 0, "save: %u scheduled tasks pending; tasks are not saved", scheduler_.pendingCount());

    for ([[maybe_unused]] const MachineId machine : declaredMachines_) {
      OLY_ASSERT(requestedStates_[machine] == NoStateIndex, "save: machine \"%.*s\" has a state request pending", static_cast<int>(machineName(Machine{machine}).size()), machineName(Machine{machine}).data());
    }

    const ecs::WorldImage image = world_.image();
    TypeCollector collector(reflection_);
    constexpr std::string_view clockName = core::Identity<Clock>::qualifiedName;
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

    writer.u32(static_cast<uint32_t>(savedResources.size()));

    for (const ecs::ResourceId resource : savedResources) {
      const ecs::ResourceInfo& info = ecs::resourceInfo(resource);
      writer.u64(info.stableId);
      writer.u32(info.size);
      writeBlock(writer, collector.descriptorOf(info.name, info.stableId), reflection_, static_cast<const std::byte*>(world_.tryResourceById(resource)), 1);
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
        writeBlock(writer, collector.descriptorOf(info.name, info.stableId), reflection_, column.data, archetype.entities.size());
      }
    }

    return writer.take();
  }
}
