#include "oly/core/stable_id.hpp"

#include <doctest/doctest.h>

static_assert(oly::core::stableIdOf("") == 0xcbf29ce484222325ULL);
static_assert(oly::core::stableIdOf("a") == 0xaf63dc4c8601ec8cULL);
static_assert(oly::core::stableIdOf("foobar") == 0x85944171f73967e8ULL);

TEST_CASE("stableIdOf matches the published FNV-1a 64 vectors") {
  CHECK(oly::core::stableIdOf("") == 0xcbf29ce484222325ULL);
  CHECK(oly::core::stableIdOf("a") == 0xaf63dc4c8601ec8cULL);
  CHECK(oly::core::stableIdOf("foobar") == 0x85944171f73967e8ULL);
}

TEST_CASE("the same short name in two namespaces gives two stable ids") {
  CHECK(oly::core::stableIdOf("game::Body") != oly::core::stableIdOf("railgun::Body"));
}
