#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include "oly/core/stable_id.hpp"

namespace oly::core {

  enum class DescriptorKind : uint8_t { Component,
                                        Tag,
                                        Event,
                                        Struct,
                                        Enum,
                                        Resource,
                                        Asset };

  enum class FieldType : uint8_t { F32,
                                   F64,
                                   I8,
                                   U8,
                                   I16,
                                   U16,
                                   I32,
                                   U32,
                                   I64,
                                   U64,
                                   Entity,
                                   Struct,
                                   Enum,
                                   Handle };

  struct FieldDescriptor {
    std::string_view name;
    FieldType type;
    uint32_t offset;
    uint32_t arrayLength; // 0 when the field is not an array
    StableId typeId; // the struct, enum or handle's asset of the field or of its elements, NoStableId otherwise
  };

  // `qualifiedName` and each field name are string literals, so they are NUL-terminated. An asset has size 0 and no fields:
  // the game writes its type.
  struct TypeDescriptor {
    std::string_view qualifiedName;
    StableId stableId;
    DescriptorKind kind;
    uint32_t size;
    uint32_t alignment;
    bool hasPadding;
    std::span<const FieldDescriptor> fields;
    std::span<const std::string_view> enumValues; // in value order, empty unless kind is Enum
  };

  // A linear search: the table holds tens of types and is read at load and by tools.
  const TypeDescriptor* findTypeDescriptor(std::span<const TypeDescriptor> table, StableId stableId) noexcept;

}
