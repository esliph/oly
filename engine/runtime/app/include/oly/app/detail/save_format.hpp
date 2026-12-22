#pragma once

// The save format, version 4. Little-endian and fixed width; a string is a u32 length and the bytes. The sections, in order:
//
//   header      the magic "OLYS", then u32 version.
//   types       u32 count; per type: u64 stable id, string qualified name, u8 kind, u32 size, u32 alignment, u8 padding flag,
//               u32 field count, per field: string name, u8 type, u32 offset, u32 array length, u64 type id (0 when the field
//               names no struct or enum); then u32 enum value count and one string per value. Every component, tag and
//               resource the save holds, app::Clock, and every struct and enum they name.
//   allocator   u32 slot count, u32 generation per slot (UINT32_MAX marks a retired slot), u32 free count, u32 slot per free
//               entry in allocation order (the next allocate takes the last).
//   engine      the bytes of app::Clock (padding zeroed), then u32 machine count and per machine u64 machine stable id, u64 state
//               stable id, string machine name and string state name (for the load report), in declaration order; only the
//               machines that are active.
//   assets      u32 count; per live asset of the asset server, in slot order: u64 asset type stable id, string path, u32 owner
//               lease count (the leases its parents hold are taken again by their loads). A handle field holds no slot: its
//               slot is the asset's index in this table plus 1 and its generation 0; a null or stale handle is all zeros.
//   resources   u32 count; per resource: u64 stable id, u32 byte count, the bytes (padding zeroed), in insertion order.
//   C++ resources  u32 count; per resource given to Engine::saveResource: u64 stable id, string qualified name (for the load
//               report), u32 byte count and the bytes its `write` made, in registration order.
//   archetypes  u64 collections (the calls to World::collectArchetypes), u32 free count and u32 per free archetype id (ascending;
//               the slot count is the free count plus the archetype count, so every count is bounded by the file), u32 count, in ascending id; per archetype: u32 id, u64 empty since (the collection count when
//               its table last became empty; read only when it has no rows), u32 component count, u64 stable id per component
//               (in the saving build's ComponentId order, tags included), u32 row count, per row u32 index and u32 generation,
//               then one block of row count * size bytes per data component, in row order, padding zeroed.
//
// Version 1 has the archetypes section as u32 count and, per archetype, only what follows "empty since" above, in creation order.
// Version 2 has no assets section, no asset type and no handle field.
// Version 3 has no C++ resources section.
// A new format version is a new number: a build reads versions 1 to 4 and writes 4. A version 1 save restores with ids in
// listed order, no free ids, collections 0 and every empty since 0.

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "oly/app/schema.generated.hpp"
#include "oly/core/reflection.hpp"
#include "oly/core/stable_id.hpp"

namespace oly::app::detail {
  static_assert(std::endian::native == std::endian::little, "the save format is little-endian: a big-endian host needs byte swaps");

  inline constexpr char SaveMagic[4] = {'O', 'L', 'Y', 'S'};
  inline constexpr uint32_t SaveVersion = 4;
  inline constexpr uint32_t OldestReadableSaveVersion = 1;

  class ByteWriter {
   private:
    std::vector<std::byte> bytes_;

   public:
    void raw(const void* data, size_t size) {
      const std::byte* first = static_cast<const std::byte*>(data);
      bytes_.insert(bytes_.end(), first, first + size);
    }

    void u8(uint8_t value) {
      raw(&value, sizeof value);
    }

    void u32(uint32_t value) {
      raw(&value, sizeof value);
    }

    void u64(uint64_t value) {
      raw(&value, sizeof value);
    }

    void string(std::string_view text) {
      u32(static_cast<uint32_t>(text.size()));
      raw(text.data(), text.size());
    }

    std::vector<std::byte> take() {
      return std::move(bytes_);
    }
  };

  // Every read past the end sets failed() and returns zero or empty: the caller checks failed() after a group of reads.
  class ByteReader {
   private:
    std::span<const std::byte> bytes_;
    size_t position_ = 0;
    bool failed_ = false;

   public:
    explicit ByteReader(std::span<const std::byte> bytes) noexcept
      : bytes_(bytes) {}

    bool failed() const noexcept {
      return failed_;
    }

    size_t position() const noexcept {
      return position_;
    }

    size_t remaining() const noexcept {
      return bytes_.size() - position_;
    }

    // Whether `count` elements of at least `elementSize` bytes can still be in the data: a count read from the bytes is checked
    // with it before it sizes anything.
    bool fits(uint64_t count, uint64_t elementSize) const noexcept {
      return elementSize == 0 || count <= remaining() / elementSize;
    }

    std::span<const std::byte> take(uint64_t size) noexcept {
      if (failed_ || size > remaining()) {
        failed_ = true;
        return {};
      }

      const std::span<const std::byte> taken = bytes_.subspan(position_, static_cast<size_t>(size));
      position_ += static_cast<size_t>(size);

      return taken;
    }

    uint8_t u8() noexcept {
      return scalar<uint8_t>();
    }

    uint32_t u32() noexcept {
      return scalar<uint32_t>();
    }

    uint64_t u64() noexcept {
      return scalar<uint64_t>();
    }

    std::string string() {
      const uint32_t size = u32();
      const std::span<const std::byte> text = take(size);

      return std::string(reinterpret_cast<const char*>(text.data()), text.size());
    }

   private:
    template <class T>
    T scalar() noexcept {
      T value{};
      const std::span<const std::byte> taken = take(sizeof(T));

      if (!taken.empty()) {
        std::memcpy(&value, taken.data(), sizeof(T));
      }

      return value;
    }
  };

  struct SavedField {
    std::string name;
    core::FieldType type;
    uint32_t offset;
    uint32_t arrayLength;
    core::StableId typeId;
    size_t typeOffset; // where the field's type byte sits in the save
  };

  struct SavedType {
    core::StableId stableId;
    std::string qualifiedName;
    core::DescriptorKind kind;
    size_t sizeOffset; // where the size of the type sits in the save
    uint32_t size;
    uint32_t alignment;
    bool hasPadding;
    std::vector<SavedField> fields;
    std::vector<std::string> enumValues;
    std::vector<size_t> enumValueOffsets; // where the first character of each value sits in the save
  };

  struct SavedMachine {
    core::StableId machine;
    core::StableId state;
    std::string machineName;
    std::string stateName;
    size_t stateOffset; // where the state's stable id sits in the save
  };

  struct SavedAsset {
    core::StableId type;
    std::string path;
    uint32_t ownerLeases;
  };

  struct SavedResource {
    core::StableId stableId;
    std::span<const std::byte> bytes;
  };

  // A resource of the World that only its own `read` understands.
  struct SavedCppResource {
    core::StableId stableId;
    std::string qualifiedName;
    std::span<const std::byte> bytes;
  };

  struct SavedArchetype {
    uint32_t id;
    uint64_t emptySince;
    std::vector<core::StableId> signature; // as saved, tags included
    uint32_t rowCount;
    std::span<const std::byte> entities; // rowCount * 8 bytes
    std::vector<std::span<const std::byte>> columns; // one per data component of the signature, in the signature's order
  };

  // Reads a whole save and checks it against itself: format, bounds, and the consistency of the allocator and the archetypes. A
  // save that fails any of it has a refusal and nothing else is read; the build that loads it is not consulted here. The
  // spans point into the bytes given to the constructor, which must outlive the reader.
  class SaveReader {
   private:
    std::string refusal_;
    std::vector<SavedType> types_;
    std::unordered_map<core::StableId, size_t> typeIndex_; // position in types_, so that growing the vector keeps it valid
    std::vector<uint32_t> generations_;
    std::vector<uint32_t> freeList_;
    std::array<std::byte, sizeof(Clock)> clock_{};
    std::vector<SavedMachine> machines_;
    std::vector<SavedAsset> assets_;
    std::vector<SavedResource> resources_;
    std::vector<SavedCppResource> cppResources_;
    std::vector<SavedArchetype> archetypes_;
    uint64_t collections_ = 0;
    uint32_t archetypeSlots_ = 0;
    std::vector<uint32_t> freeArchetypeIds_;

   public:
    explicit SaveReader(std::span<const std::byte> bytes);

    bool ok() const noexcept {
      return refusal_.empty();
    }

    const std::string& refusal() const noexcept {
      return refusal_;
    }

    const std::vector<SavedType>& types() const noexcept {
      return types_;
    }

    const SavedType* findType(core::StableId stableId) const noexcept;

    const std::vector<uint32_t>& generations() const noexcept {
      return generations_;
    }

    const std::vector<uint32_t>& freeList() const noexcept {
      return freeList_;
    }

    Clock clock() const noexcept {
      Clock clock;
      std::memcpy(&clock, clock_.data(), sizeof clock);

      return clock;
    }

    const std::vector<SavedMachine>& machines() const noexcept {
      return machines_;
    }

    const std::vector<SavedAsset>& assets() const noexcept {
      return assets_;
    }

    const std::vector<SavedResource>& resources() const noexcept {
      return resources_;
    }

    const std::vector<SavedCppResource>& cppResources() const noexcept {
      return cppResources_;
    }

    const std::vector<SavedArchetype>& archetypes() const noexcept {
      return archetypes_;
    }

    uint64_t collections() const noexcept {
      return collections_;
    }

    uint32_t archetypeSlots() const noexcept {
      return archetypeSlots_;
    }

   private:
    void readTypeTable(ByteReader& reader, uint32_t version);
    void checkTypeGeometry();
    void readAllocator(ByteReader& reader);
    void readEngine(ByteReader& reader);
    void readAssets(ByteReader& reader);
    void readResources(ByteReader& reader);
    void readCppResources(ByteReader& reader);
    void readArchetypes(ByteReader& reader, uint32_t version);
    void refuse(std::string reason);
    bool checkAllocator();
    void checkArchetypes();
  };

  // For tests: how many columns the last Engine::restore converted field by field. A save from the same build converts none but
  // the columns that hold a handle, whose slots are rewritten.
  uint32_t lastConvertedColumnCount() noexcept;
}
