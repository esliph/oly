#include "oly/math/hash.hpp"

#include <doctest/doctest.h>

#include <bit>
#include <cstdint>

#include "oly/ecs/entity.hpp"

namespace {

  uint32_t bitsOf(float value) {
    return std::bit_cast<uint32_t>(value);
  }

}

TEST_CASE("hashUnit of a key gives fixed bits") {
  CHECK(bitsOf(oly::math::hashUnit(0)) == 0x3f6220a8u);
  CHECK(bitsOf(oly::math::hashUnit(1)) == 0x3f110a2du);
}

TEST_CASE("hashUnit of an entity changes with the salt, the generation and the index") {
  CHECK(bitsOf(oly::math::hashUnit(oly::ecs::Entity{7, 3}, 0)) == 0x3f68475au);
  CHECK(bitsOf(oly::math::hashUnit(oly::ecs::Entity{7, 3}, 1)) == 0x3f515da1u);
  CHECK(bitsOf(oly::math::hashUnit(oly::ecs::Entity{7, 4}, 0)) == 0x3f21bd5fu);
  CHECK(bitsOf(oly::math::hashUnit(oly::ecs::Entity{8, 3}, 0)) == 0x3eeae816u);
}
