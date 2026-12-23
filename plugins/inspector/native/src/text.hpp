#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "oly/assets/server.hpp"
#include "oly/core/reflection.hpp"
#include "oly/inspector/plugin.hpp"

namespace oly::inspector {

  // False for a struct or enum field whose type the table lacks and for an enum whose size is not 1, 2, 4 or 8 bytes. Only a
  // hand-written table passed to Engine::declareReflection holds them; the inspector shows no row for them and writes none.
  bool isInspectable(core::FieldType type, const core::TypeDescriptor* valueType);

  uint32_t elementSize(core::FieldType type, const core::TypeDescriptor* valueType);

  std::string formatValue(const std::byte* field, core::FieldType type, const core::TypeDescriptor* valueType, const assets::AssetServer& assets);

  // Writes `out`, which holds elementSize(type, valueType) bytes, only when it returns None.
  WriteError parseValue(std::string_view text, core::FieldType type, const core::TypeDescriptor* valueType, std::span<std::byte> out);

}
