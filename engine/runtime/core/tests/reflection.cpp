#include "oly/core/reflection.hpp"

#include <doctest/doctest.h>

#include "oly/core/stable_id.hpp"

TEST_CASE("findTypeDescriptor finds a descriptor by stable id, and nothing for an unknown id") {
  constexpr oly::core::TypeDescriptor table[] = {
    {"test::A", oly::core::stableIdOf("test::A"), oly::core::DescriptorKind::Struct, 4, 4, false, {}, {}},
    {"test::B", oly::core::stableIdOf("test::B"), oly::core::DescriptorKind::Tag, 0, 1, false, {}, {}},
  };

  const oly::core::TypeDescriptor* found = oly::core::findTypeDescriptor(table, oly::core::stableIdOf("test::B"));

  CHECK(found == &table[1]);
  CHECK(oly::core::findTypeDescriptor(table, oly::core::stableIdOf("test::C")) == nullptr);
}
