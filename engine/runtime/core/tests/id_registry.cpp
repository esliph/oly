#include "oly/core/id_registry.hpp"

#include <doctest/doctest.h>

TEST_CASE("ids start at 1 in resolution order") {
  oly::core::IdRegistry registry;

  CHECK(registry.resolve(0x10, "a::A") == 1);
  CHECK(registry.resolve(0x20, "b::B") == 2);
  CHECK(registry.resolve(0x30, "c::C") == 3);
  CHECK(registry.count() == 3);
}

TEST_CASE("resolving again returns the same id") {
  oly::core::IdRegistry registry;

  const uint32_t first = registry.resolve(0x10, "a::A");

  registry.resolve(0x20, "b::B");

  CHECK(registry.resolve(0x10, "a::A") == first);
  CHECK(registry.count() == 2);
}

TEST_CASE("find returns UnresolvedId for an unknown id") {
  oly::core::IdRegistry registry;

  registry.resolve(0x10, "a::A");

  CHECK(registry.find(0x99) == oly::core::UnresolvedId);
  CHECK(registry.find(0x10) == 1);
}

TEST_CASE("name and stableId return what was resolved") {
  oly::core::IdRegistry registry;

  registry.resolve(0x10, "a::A");

  const uint32_t second = registry.resolve(0x20, "b::B");

  CHECK(registry.name(second) == "b::B");
  CHECK(registry.stableId(second) == 0x20);
  CHECK(registry.name(1) == "a::A");
}
