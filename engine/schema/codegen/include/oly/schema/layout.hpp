#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "oly/schema/schema.hpp"

namespace oly::schema {

  uint32_t scalarSize(ScalarType type);

  // `entity` is oly::ecs::Entity: two u32, alignment 4.
  uint32_t scalarAlignment(ScalarType type);

  inline constexpr uint64_t MaxTypeSize = 0x7FFFFFFF;

  // A handle field is oly::assets::Handle<T>: a slot and a generation, two u32.
  inline constexpr uint32_t HandleSize = 8;
  inline constexpr uint32_t HandleAlignment = 4;

  // Fills each field's offset. Returns nothing when the size exceeds MaxTypeSize. A field of kind Struct or Enum must name a
  // type of `own` or `visible` that already has a namespace.
  std::optional<Layout> computeLayout(std::vector<Field>& fields, const Schema& own, std::span<const Schema* const> visible);

  bool hasPadding(const std::vector<Field>& fields, const Layout& layout, const Schema& own, std::span<const Schema* const> visible);

}
