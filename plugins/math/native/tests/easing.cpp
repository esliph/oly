#include "oly/math/easing.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace {

  using Easing = float (*)(float);

  constexpr std::array<Easing, 6> Curves{oly::math::easeInQuadratic, oly::math::easeOutQuadratic, oly::math::easeInCubic, oly::math::easeOutCubic, oly::math::easeOutBack, oly::math::easeOutBounce};

  constexpr int Samples = 1000;

  uint32_t bitsOf(float value) {
    return std::bit_cast<uint32_t>(value);
  }

}

TEST_CASE("every curve starts at 0, ends at 1 and clamps the amount") {
  for (const Easing curve : Curves) {
    CHECK(curve(0.0f) == 0.0f);
    CHECK(curve(-1.0f) == 0.0f);
    CHECK(curve(1.0f) == 1.0f);
    CHECK(curve(1.5f) == 1.0f);
  }
}

TEST_CASE("every curve gives fixed bits") {
  constexpr std::array<uint32_t, Curves.size()> Expected{0x3db851ecu, 0x3f028f5cu, 0x3cdd2f1cu, 0x3f283127u, 0x3f6839d2u, 0x3f2e3d72u};

  for (std::size_t index = 0; index < Curves.size(); ++index) {
    CAPTURE(index);
    CHECK(bitsOf(Curves[index](0.3f)) == Expected[index]);
  }
}

TEST_CASE("easeOutBounce gives fixed bits in its other arcs") {
  CHECK(bitsOf(oly::math::easeOutBounce(0.5f)) == 0x3f440000u);
  CHECK(bitsOf(oly::math::easeOutBounce(0.8f)) == 0x3f70a3d7u);
  CHECK(bitsOf(oly::math::easeOutBounce(0.95f)) == 0x3f7c0a3du);
}

TEST_CASE("easeOutBack passes the end by 10%") {
  float highest = 0.0f;

  for (int sample = 0; sample <= Samples; ++sample) {
    highest = std::max(highest, oly::math::easeOutBack(static_cast<float>(sample) / Samples));
  }

  CHECK(highest == doctest::Approx(1.1f).epsilon(0.001));
}
