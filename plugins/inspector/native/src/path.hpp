#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "oly/core/reflection.hpp"

namespace oly::inspector {

  struct ResolvedField {
    uint32_t offset;
    core::FieldType type;
    const core::TypeDescriptor* valueType; // the struct or enum descriptor of the field, null otherwise
  };

  // `fieldPath` is what follows the qualified name: any sequence of `.<field>` and `[<index>]`. It must end on a value,
  // never on a struct or an array.
  std::optional<ResolvedField> resolve(std::span<const core::TypeDescriptor> table, const core::TypeDescriptor& type, std::string_view fieldPath);

}
