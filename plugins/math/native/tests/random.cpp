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
