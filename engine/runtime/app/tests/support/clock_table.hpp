#pragma once

#include "oly/core/reflection.hpp"

// The smallest table a save can be written with: the engine's own Clock.
inline constexpr oly::core::FieldDescriptor clockFields[] = {
  {"steps", oly::core::FieldType::U64, 0, 0, oly::core::NoStableId},
  {"accumulator", oly::core::FieldType::F64, 8, 0, oly::core::NoStableId},
  {"paused", oly::core::FieldType::U8, 16, 0, oly::core::NoStableId},
};

inline constexpr oly::core::TypeDescriptor clockTable[] = {
  {"app::Clock", oly::core::stableIdOf("app::Clock"), oly::core::DescriptorKind::Struct, 24, 8, true, clockFields, {}},
};
