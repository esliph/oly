#include <algorithm>
#include <format>
#include <set>
#include <utility>

#include "conversion.hpp"
#include "oly/app/detail/save_format.hpp"
#include "oly/assets/source.hpp"

namespace oly::app::detail {
  namespace {
    constexpr uint64_t MinimumTypeBytes = 30;
    constexpr uint64_t MinimumFieldBytes = 21;
    constexpr uint64_t EntityBytes = 8;
    constexpr uint32_t RetiredGeneration = UINT32_MAX;

    std::string hex(core::StableId stableId) {
      return std::format("{:016x}", stableId);
    }
  }

  SaveReader::SaveReader(std::span<const std::byte> bytes) {
    ByteReader reader(bytes);
    const std::span<const std::byte> magic = reader.take(sizeof SaveMagic);

    if (reader.failed()) {
      refuse("the save is truncated: it ends inside the header");
      return;
    }

    if (std::memcmp(magic.data(), SaveMagic, sizeof SaveMagic) != 0) {
      refuse("not a save: the magic is wrong");
      return;
    }

    const uint32_t version = reader.u32();

    if (reader.failed()) {
      refuse("the save is truncated: it ends inside the header");
      return;
    }

    if (version < OldestReadableSaveVersion || version > SaveVersion) {
      refuse("the save is format version " + std::to_string(version) + " and this build reads versions " + std::to_string(OldestReadableSaveVersion) + " to " + std::to_string(SaveVersion));
      return;
    }

    readTypeTable(reader, version);

    if (ok()) {
      checkTypeGeometry();
    }

    if (ok()) {
      readAllocator(reader);
    }

    if (ok()) {
      readEngine(reader);
    }

    if (ok() && version >= 3) {
      readAssets(reader);
    }

    if (ok()) {
      readResources(reader);
    }

    if (ok() && version >= 4) {
      readCppResources(reader);
    }

    if (ok()) {
      readArchetypes(reader, version);
    }

    if (ok() && reader.remaining() != 0) {
      refuse("the save has " + std::to_string(reader.remaining()) + " bytes after its last section");
    }

    if (ok() && checkAllocator()) {
      checkArchetypes();
    }
  }

  const SavedType* SaveReader::findType(core::StableId stableId) const noexcept {
    const auto found = typeIndex_.find(stableId);

    return found == typeIndex_.end() ? nullptr : &types_[found->second];
  }

  void SaveReader::refuse(std::string reason) {
    if (refusal_.empty()) {
      refusal_ = std::move(reason);
    }
  }

  void SaveReader::readTypeTable(ByteReader& reader, uint32_t version) {
    const core::DescriptorKind lastKind = version >= 3 ? core::DescriptorKind::Asset : core::DescriptorKind::Resource;
    const core::FieldType lastFieldType = version >= 3 ? core::FieldType::Handle : core::FieldType::Enum;
    const uint32_t count = reader.u32();

    if (reader.failed() || !reader.fits(count, MinimumTypeBytes)) {
      refuse("the save is truncated: it ends inside the type table");
      return;
    }

    types_.reserve(count);

    for (uint32_t index = 0; index < count; ++index) {
      SavedType type{};
      type.stableId = reader.u64();
      type.qualifiedName = reader.string();
      const uint8_t kind = reader.u8();
      type.sizeOffset = reader.position();
      type.size = reader.u32();
      type.alignment = reader.u32();
      type.hasPadding = reader.u8() != 0;
      const uint32_t fieldCount = reader.u32();

      if (reader.failed() || !reader.fits(fieldCount, MinimumFieldBytes)) {
        refuse("the save is truncated: it ends inside the type table");
        return;
      }

      if (kind > std::to_underlying(lastKind)) {
        refuse("the type " + type.qualifiedName + " has an unknown kind " + std::to_string(kind));
        return;
      }

      type.kind = static_cast<core::DescriptorKind>(kind);
      type.fields.reserve(fieldCount);

      for (uint32_t field = 0; field < fieldCount; ++field) {
        SavedField saved{};
        saved.name = reader.string();
        saved.typeOffset = reader.position();
        const uint8_t fieldType = reader.u8();
        saved.offset = reader.u32();
        saved.arrayLength = reader.u32();
        saved.typeId = reader.u64();

        if (reader.failed()) {
          refuse("the save is truncated: it ends inside the type table");
          return;
        }

        if (fieldType > std::to_underlying(lastFieldType)) {
          refuse("the field " + type.qualifiedName + "." + saved.name + " has an unknown type " + std::to_string(fieldType));
          return;
        }

        saved.type = static_cast<core::FieldType>(fieldType);
        type.fields.push_back(std::move(saved));
      }

      const uint32_t valueCount = reader.u32();

      if (reader.failed() || !reader.fits(valueCount, sizeof(uint32_t))) {
        refuse("the save is truncated: it ends inside the type table");
        return;
      }

      for (uint32_t value = 0; value < valueCount; ++value) {
        type.enumValueOffsets.push_back(reader.position() + sizeof(uint32_t));
        type.enumValues.push_back(reader.string());
      }

      if (reader.failed()) {
        refuse("the save is truncated: it ends inside the type table");
        return;
      }

      if (!typeIndex_.emplace(type.stableId, types_.size()).second) {
        refuse("the save names the type " + type.qualifiedName + " twice");
        return;
      }

      types_.push_back(std::move(type));
    }
  }

  // The conversion indexes saved bytes by these offsets and sizes, so none may lead outside its type.
  void SaveReader::checkTypeGeometry() {
    for (const SavedType& type : types_) {
      const bool integerSized = type.size == 1 || type.size == 2 || type.size == 4 || type.size == 8;

      if (type.kind == core::DescriptorKind::Enum && !integerSized) {
        refuse("the enum " + type.qualifiedName + " has the size " + std::to_string(type.size) + ", which no integer has");
        return;
      }

      const bool sizeless = type.kind == core::DescriptorKind::Tag || type.kind == core::DescriptorKind::Event || type.kind == core::DescriptorKind::Asset;

      if (!sizeless && type.size == 0) {
        refuse("the type " + type.qualifiedName + " has the size 0");
        return;
      }
    }

    for (const SavedType& type : types_) {
      for (const SavedField& field : type.fields) {
        uint64_t elementSize = scalarSize(field.type);

        if (field.type == core::FieldType::Struct || field.type == core::FieldType::Enum || field.type == core::FieldType::Handle) {
          const SavedType* nested = findType(field.typeId);
          const core::DescriptorKind expected = field.type == core::FieldType::Struct ? core::DescriptorKind::Struct : field.type == core::FieldType::Enum ? core::DescriptorKind::Enum :
                                                                                                                                                             core::DescriptorKind::Asset;

          if (nested == nullptr || nested->kind != expected) {
            refuse("the field " + type.qualifiedName + "." + field.name + " names a type that the save does not describe as a " + (field.type == core::FieldType::Struct ? "struct" : field.type == core::FieldType::Enum ? "enum" :
                                                                                                                                                                                                                            "asset"));
            return;
          }

          if (field.type != core::FieldType::Handle) {
            elementSize = nested->size;
          }
        }

        const uint64_t end = static_cast<uint64_t>(field.offset) + elementSize * std::max<uint64_t>(1, field.arrayLength);

        if (end > type.size) {
          refuse("the field " + type.qualifiedName + "." + field.name + " ends at byte " + std::to_string(end) + ", outside its type of " + std::to_string(type.size) + " bytes");
          return;
        }
      }
    }
  }

  void SaveReader::readAllocator(ByteReader& reader) {
    const uint32_t slotCount = reader.u32();

    if (reader.failed() || !reader.fits(slotCount, sizeof(uint32_t))) {
      refuse("the save is truncated: it ends inside the allocator");
      return;
    }

    generations_.resize(slotCount);

    for (uint32_t& generation : generations_) {
      generation = reader.u32();
    }

    const uint32_t freeCount = reader.u32();

    if (reader.failed() || !reader.fits(freeCount, sizeof(uint32_t))) {
      refuse("the save is truncated: it ends inside the allocator");
      return;
    }

    freeList_.resize(freeCount);

    for (uint32_t& slot : freeList_) {
      slot = reader.u32();
    }

    if (reader.failed()) {
      refuse("the save is truncated: it ends inside the allocator");
    }
  }

  void SaveReader::readEngine(ByteReader& reader) {
    const std::span<const std::byte> clock = reader.take(clock_.size());

    if (!clock.empty()) {
      std::memcpy(clock_.data(), clock.data(), clock_.size());
    }

    const uint32_t machineCount = reader.u32();

    if (reader.failed() || !reader.fits(machineCount, 2 * sizeof(uint64_t) + 2 * sizeof(uint32_t))) {
      refuse("the save is truncated: it ends inside the engine part");
      return;
    }

    for (uint32_t index = 0; index < machineCount; ++index) {
      SavedMachine machine{};
      machine.machine = reader.u64();
      machine.stateOffset = reader.position();
      machine.state = reader.u64();
      machine.machineName = reader.string();
      machine.stateName = reader.string();
      machines_.push_back(std::move(machine));
    }

    if (reader.failed()) {
      refuse("the save is truncated: it ends inside the engine part");
    }
  }

  void SaveReader::readAssets(ByteReader& reader) {
    const uint32_t count = reader.u32();

    if (reader.failed() || !reader.fits(count, sizeof(uint64_t) + 2 * sizeof(uint32_t))) {
      refuse("the save is truncated: it ends inside the assets");
      return;
    }

    std::set<std::string_view> paths;
    assets_.reserve(count);

    for (uint32_t index = 0; index < count; ++index) {
      SavedAsset asset{};
      asset.type = reader.u64();
      asset.path = reader.string();
      asset.ownerLeases = reader.u32();

      if (reader.failed()) {
        refuse("the save is truncated: it ends inside the assets");
        return;
      }

      // An asset source reads under its root, and a path from a file must not reach outside it.
      if (!assets::staysUnderRoot(asset.path)) {
        refuse("the save names the asset path " + asset.path + ", which leaves the asset root");
        return;
      }

      assets_.push_back(std::move(asset));
    }

    for (const SavedAsset& asset : assets_) {
      if (!paths.insert(asset.path).second) {
        refuse("the save names the asset " + asset.path + " twice");
        return;
      }
    }
  }

  void SaveReader::readResources(ByteReader& reader) {
    const uint32_t count = reader.u32();

    if (reader.failed() || !reader.fits(count, sizeof(uint64_t) + sizeof(uint32_t))) {
      refuse("the save is truncated: it ends inside the resources");
      return;
    }

    for (uint32_t index = 0; index < count; ++index) {
      SavedResource resource{};
      resource.stableId = reader.u64();
      const uint32_t size = reader.u32();
      resource.bytes = reader.take(size);

      if (reader.failed()) {
        refuse("the save is truncated: it ends inside the resources");
        return;
      }

      const SavedType* type = findType(resource.stableId);

      if (type == nullptr) {
        refuse("the save holds the resource " + hex(resource.stableId) + " without a type");
        return;
      }

      if (type->kind != core::DescriptorKind::Resource) {
        refuse("the save lists " + type->qualifiedName + " as a resource, but it is not a resource");
        return;
      }

      if (size != type->size) {
        refuse("the save holds " + std::to_string(size) + " bytes for the resource " + type->qualifiedName + ", whose type is " + std::to_string(type->size) + " bytes");
        return;
      }

      resources_.push_back(resource);
    }
  }

  void SaveReader::readCppResources(ByteReader& reader) {
    const uint32_t count = reader.u32();

    if (reader.failed() || !reader.fits(count, sizeof(uint64_t) + 2 * sizeof(uint32_t))) {
      refuse("the save is truncated: it ends inside the C++ resources");
      return;
    }

    std::set<core::StableId> stableIds;

    for (uint32_t index = 0; index < count; ++index) {
      SavedCppResource resource{};
      resource.stableId = reader.u64();
      resource.qualifiedName = reader.string();
      const uint32_t size = reader.u32();
      resource.bytes = reader.take(size);

      if (reader.failed()) {
        refuse("the save is truncated: it ends inside the C++ resources");
        return;
      }

      if (!stableIds.insert(resource.stableId).second) {
        refuse("the save names the C++ resource " + resource.qualifiedName + " twice");
        return;
      }

      cppResources_.push_back(std::move(resource));
    }
  }

  void SaveReader::readArchetypes(ByteReader& reader, uint32_t version) {
    if (version >= 2) {
      collections_ = reader.u64();
      const uint32_t freeCount = reader.u32();

      if (reader.failed() || !reader.fits(freeCount, sizeof(uint32_t))) {
        refuse("the save is truncated: it ends inside the free archetype ids");
        return;
      }

      freeArchetypeIds_.reserve(freeCount);

      for (uint32_t index = 0; index < freeCount; ++index) {
        freeArchetypeIds_.push_back(reader.u32());
      }
    }

    const uint32_t count = reader.u32();
    archetypeSlots_ = count + static_cast<uint32_t>(freeArchetypeIds_.size());

    if (reader.failed() || !reader.fits(count, 2 * sizeof(uint32_t))) {
      refuse("the save is truncated: it ends inside the archetypes");
      return;
    }

    archetypes_.reserve(count);

    for (uint32_t index = 0; index < count; ++index) {
      SavedArchetype archetype{};
      archetype.id = index;

      if (version >= 2) {
        archetype.id = reader.u32();
        archetype.emptySince = reader.u64();
      }

      const uint32_t componentCount = reader.u32();

      if (reader.failed() || !reader.fits(componentCount, sizeof(uint64_t))) {
        refuse("the save is truncated: it ends inside the archetypes");
        return;
      }

      for (uint32_t component = 0; component < componentCount; ++component) {
        archetype.signature.push_back(reader.u64());
      }

      archetype.rowCount = reader.u32();
      archetype.entities = reader.take(static_cast<uint64_t>(archetype.rowCount) * EntityBytes);

      for (const core::StableId stableId : archetype.signature) {
        const SavedType* type = findType(stableId);

        if (reader.failed()) {
          break;
        }

        if (type == nullptr || (type->kind != core::DescriptorKind::Component && type->kind != core::DescriptorKind::Tag)) {
          refuse("an archetype of the save holds the component " + hex(stableId) + " without a type");
          return;
        }

        if (type->kind == core::DescriptorKind::Component) {
          archetype.columns.push_back(reader.take(static_cast<uint64_t>(archetype.rowCount) * type->size));
        }
      }

      if (reader.failed()) {
        refuse("the save is truncated: it ends inside the archetypes");
        return;
      }

      archetypes_.push_back(std::move(archetype));
    }
  }

  bool SaveReader::checkAllocator() {
    for (const SavedArchetype& archetype : archetypes_) {
      for (size_t row = 0; row < archetype.rowCount; ++row) {
        uint32_t index = 0;
        uint32_t generation = 0;
        std::memcpy(&index, archetype.entities.data() + row * EntityBytes, sizeof index);
        std::memcpy(&generation, archetype.entities.data() + row * EntityBytes + sizeof index, sizeof generation);

        if (index >= generations_.size() || generations_[index] != generation || generation == RetiredGeneration) {
          refuse("the save places the entity " + std::to_string(index) + ":" + std::to_string(generation) + " that its allocator does not hold alive");
          return false;
        }
      }
    }

    return true;
  }

  // The first archetype is the empty one, no signature repeats, and every slot is alive in one row, free once, or retired.
  void SaveReader::checkArchetypes() {
    if (archetypes_.empty() || !archetypes_.front().signature.empty()) {
      refuse("the first archetype of the save is not the empty one");
      return;
    }

    if (archetypes_.front().id != 0) {
      refuse("the first archetype of the save has id " + std::to_string(archetypes_.front().id) + ", not 0");
      return;
    }

    for (size_t index = 0; index < freeArchetypeIds_.size(); ++index) {
      const uint32_t freeId = freeArchetypeIds_[index];
      const bool ascending = index == 0 || freeId > freeArchetypeIds_[index - 1];
      const bool held = std::any_of(archetypes_.begin(), archetypes_.end(), [freeId](const SavedArchetype& archetype) { return archetype.id == freeId; });

      if (!ascending || freeId >= archetypeSlots_ || held) {
        refuse("the free archetype ids of the save are not ascending, below its slot count and apart from the archetype ids");
        return;
      }
    }

    std::set<std::vector<core::StableId>> signatures;
    std::vector<uint8_t> placed(generations_.size(), 0);

    for (size_t index = 0; index < archetypes_.size(); ++index) {
      const SavedArchetype& archetype = archetypes_[index];

      if ((index > 0 && archetype.id <= archetypes_[index - 1].id) || archetype.id >= archetypeSlots_) {
        refuse("the archetype ids of the save are not ascending and below its slot count");
        return;
      }

      if (archetype.rowCount == 0 && archetype.emptySince > collections_) {
        refuse("an archetype of the save has been empty since a collection after the last one");
        return;
      }

      std::vector<core::StableId> sorted = archetype.signature;
      std::sort(sorted.begin(), sorted.end());

      if (std::adjacent_find(sorted.begin(), sorted.end()) != sorted.end() || !signatures.insert(sorted).second) {
        refuse("two archetypes of the save, or two components of one, have the same signature");
        return;
      }

      for (size_t row = 0; row < archetype.rowCount; ++row) {
        uint32_t index = 0;
        std::memcpy(&index, archetype.entities.data() + row * EntityBytes, sizeof index);

        if (placed[index] != 0) {
          refuse("the save places the entity slot " + std::to_string(index) + " in two rows");
          return;
        }

        placed[index] = 1;
      }
    }

    for (const uint32_t slot : freeList_) {
      if (slot >= placed.size() || placed[slot] != 0 || generations_[slot] == RetiredGeneration) {
        refuse("the free slot " + std::to_string(slot) + " of the save is not free");
        return;
      }

      placed[slot] = 2;
    }

    for (size_t slot = 0; slot < placed.size(); ++slot) {
      if (placed[slot] == 0 && generations_[slot] != RetiredGeneration) {
        refuse("the slot " + std::to_string(slot) + " of the save is neither alive, free nor retired");
        return;
      }
    }
  }
}
