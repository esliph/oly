#include "oly/math/random.hpp"

#include <doctest/doctest.h>

#include <bit>
#include <cstdint>

#include "oly/math/schema.generated.hpp"

namespace {

  using oly::math::Random;

  constexpr int Draws = 10000;

  uint32_t bitsOf(float value) {
    return std::bit_cast<uint32_t>(value);
  }

}

TEST_CASE("nextBits follows SplitMix64") {
  Random random{1234567};
  Random zeroSeeded{0};

  CHECK(oly::math::nextBits(random) == 0x599ed017fb08fc85ull);
  CHECK(oly::math::nextBits(random) == 0x2c73f08458540fa5ull);
  CHECK(oly::math::nextBits(random) == 0x883ebce5a3f27c77ull);

  CHECK(oly::math::nextBits(zeroSeeded) == 0xe220a8397b1dcdafull);
}

TEST_CASE("unit and between give fixed bits") {
  Random forUnit{42};
  Random forBetween{42};

  CHECK(bitsOf(oly::math::unit(forUnit)) == 0x3f3dd732u);
  CHECK(bitsOf(oly::math::between(forBetween, -3.0f, 5.0f)) == 0x403bae64u);
}

TEST_CASE("below gives fixed integers") {
  Random random{42};

  CHECK(oly::math::below(random, 10) == 7);
  CHECK(oly::math::below(random, 10) == 1);
  CHECK(oly::math::below(random, 10) == 2);
  CHECK(oly::math::below(random, 10) == 3);
}

TEST_CASE("unit and below stay in their ranges") {
  Random random{42};

  for (int draw = 0; draw < Draws; ++draw) {
    const float value = oly::math::unit(random);

    REQUIRE(value >= 0.0f);
    REQUIRE(value < 1.0f);

    REQUIRE(oly::math::below(random, 1) == 0);
    REQUIRE(oly::math::below(random, UINT32_MAX) < UINT32_MAX);
  }
}

TEST_CASE("between of a Vector2 draws x and then y") {
  Random random{42};

  const oly::math::Vector2 point = oly::math::between(random, {0.0f, 0.0f}, {640.0f, 360.0f});

  CHECK(bitsOf(point.x) == 0x43ed4cfeu);
  CHECK(bitsOf(point.y) == 0x4266455du);
}

TEST_CASE("chance 0 never happens and chance 1 always does") {
  Random random{42};

  for (int draw = 0; draw < Draws; ++draw) {
    REQUIRE_FALSE(oly::math::chance(random, 0.0f));
    REQUIRE(oly::math::chance(random, 1.0f));
  }
}

TEST_CASE("chance draws once, like unit") {
  Random forChance{42};
  Random forUnit{42};

  oly::math::chance(forChance, 0.5f);
  oly::math::unit(forUnit);

  CHECK(forChance.state == forUnit.state);
}
