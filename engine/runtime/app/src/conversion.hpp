#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "oly/app/detail/save_format.hpp"
#include "oly/assets/handle.hpp"
#include "oly/core/reflection.hpp"

namespace oly::app::detail {
  // The bytes of one element of a scalar field type; 0 for a struct or an enum, which take the size of their type.
  size_t scalarSize(core::FieldType type) noexcept;

  // Whether a value of the type holds a handle field, inside a nested struct or an array included.
  bool holdsHandle(const core::TypeDescriptor& type, std::span<const core::TypeDescriptor> table);

  // Equal field for field: kind, size, alignment, field names, types, offsets and lengths, enum value names in order, and the
  // structs and enums the fields name, by stable id, recursively.
  bool typesMatch(const SavedType& saved, const core::TypeDescriptor& local, const SaveReader& reader, std::span<const core::TypeDescriptor> table);

  // The fields a conversion dropped and zeroed, as "<type>.<field>" (nested fields as "<type>.<field>.<field>").
  struct ConversionNotes {
    std::vector<std::string> droppedFields;
    std::vector<std::string> zeroedFields;
  };

  // How the values of a saved type become values of the type with the same stable id in this build: each field is copied by name,
  // a field the save lacks is zero (the null entity for an entity), a field the build lacks is dropped, a struct is converted
  // the same way and an enum by the name of its value. A handle keeps the index into the save's assets that it holds until
  // rewriteHandles maps it to the restored asset. A field whose type, kind or array length changed cannot be converted.
  class TypeConversion {
   private:
    struct Field {
      enum class Action : uint8_t { Copy,
                                    Enum,
                                    Struct,
                                    NullEntity,
                                    Handle };

      Action action;
      uint32_t sourceOffset;
      uint32_t destinationOffset;
      uint32_t elements;
      uint32_t elementSize; // Copy, NullEntity and Handle
      uint32_t sourceElementSize; // Enum and Struct
      uint32_t destinationElementSize;
      std::vector<uint32_t> enumMap; // by saved value: the value of the same name here, or InvalidValue
      std::string enumName;
      std::string handlePath; // "<type>.<field>", for the refusal of a handle
      core::StableId assetType; // Handle: the asset type its saved entry must have
      std::unique_ptr<TypeConversion> nested;
    };

    static constexpr uint32_t InvalidValue = UINT32_MAX;

    uint32_t sourceSize_ = 0;
    uint32_t destinationSize_ = 0;
    std::span<const SavedAsset> savedAssets_; // what a saved handle indexes
    bool holdsHandle_ = false;
    std::vector<Field> fields_;

   public:
    // The refusal when a field cannot be converted. `path` is the name the notes use for this type.
    static std::expected<std::unique_ptr<TypeConversion>, std::string> plan(const SaveReader& reader, const SavedType& saved, const core::TypeDescriptor& local, std::span<const core::TypeDescriptor> table, const std::string& path, ConversionNotes& notes);

    // `rows` values from `source` into `destination`, which holds zeros. An error when a saved enum value has no name in this
    // build.
    std::expected<void, std::string> convert(const std::byte* source, size_t rows, std::byte* destination) const;

    bool holdsHandle() const noexcept {
      return holdsHandle_;
    }

    // `rows` converted values in `destination`: each handle that holds the index of a saved asset becomes `handles[index]`.
    void rewriteHandles(std::byte* destination, size_t rows, std::span<const assets::UntypedHandle> handles) const;

   private:
    // A NullEntity field for each entity inside `type` (nested structs and arrays included) placed at `baseOffset`.
    void planNullEntities(const core::TypeDescriptor& type, uint32_t baseOffset, std::span<const core::TypeDescriptor> table);

    std::expected<void, std::string> convertValue(const std::byte* source, std::byte* destination) const;
    void rewriteValue(std::byte* destination, std::span<const assets::UntypedHandle> handles) const;
  };
}
