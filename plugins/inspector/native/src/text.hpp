#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "oly/core/reflection.hpp"
#include "oly/inspector/plugin.hpp"

namespace oly::inspector {
  uint32_t elementSize(core::FieldType type, const core::TypeDescriptor* valueType);

  std::string formatValue(const std::byte* field, core::FieldType type, const core::TypeDescriptor* valueType);

  // Writes `out`, which holds elementSize(type, valueType) bytes, only when it returns None.
  WriteError parseValue(std::string_view text, core::FieldType type, const core::TypeDescriptor* valueType, std::span<std::byte> out);
}
