#include "oly/math/vector.hpp"

#include <doctest/doctest.h>

#include <bit>
#include <cstdint>
#include <numbers>

#include "oly/math/schema.generated.hpp"

namespace {

  using oly::math::Vector2;

  constexpr Vector2 Sample{0.3f, -0.7f};

  struct Planar {
    float x;
    float y;
  };

  struct Spatial {
    float x;
    float y;
    float z;
  };

  struct Cell {
    int x;
    int y;
  };

  template <class T>
  constexpr bool IsAccepted = requires(const T& value) { oly::math::vectorOf(value); };

  static_assert(IsAccepted<Planar>);
  static_assert(!IsAccepted<Spatial>);
  static_assert(!IsAccepted<Cell>);

  uint32_t bitsOf(float value) {
    return std::bit_cast<uint32_t>(value);
  }

}

TEST_CASE("vectorOf reads x and y") {
  const Vector2 vector = oly::math::vectorOf(Planar{1.0f, 2.0f});

  CHECK(vector.x == 1.0f);
  CHECK(vector.y == 2.0f);
}

TEST_CASE("the operators work field by field") {
  const Vector2 sum = Sample + Vector2{1.0f, 1.0f};
  const Vector2 difference = Sample - Vector2{1.0f, 1.0f};
  const Vector2 scaled = Sample * 2.0f;

  CHECK(sum.x == 1.3f);
  CHECK(sum.y == doctest::Approx(0.3f));
  CHECK(difference.x == doctest::Approx(-0.7f));
  CHECK(difference.y == -1.7f);
  CHECK(scaled.x == 0.6f);
  CHECK(scaled.y == -1.4f);
}

TEST_CASE("dot, length and normalize give fixed bits") {
  const Vector2 unit = oly::math::normalize(Sample);

  CHECK(bitsOf(oly::math::dot(Sample, Vector2{1.1f, 0.9f})) == 0xbe999999u);
  CHECK(bitsOf(oly::math::length(Sample)) == 0x3f42f6bbu);
  CHECK(bitsOf(unit.x) == 0x3ec9afcbu);
  CHECK(bitsOf(unit.y) == 0xbf6b4d17u);
}

TEST_CASE("length and normalize survive squares out of the range of a float") {
  const Vector2 unit = oly::math::normalize(Vector2{1e-22f, 0.0f});

  CHECK(unit.x == 1.0f);
  CHECK(unit.y == 0.0f);

  CHECK(oly::math::length(Vector2{3e30f, 4e30f}) == doctest::Approx(5e30f));
}

TEST_CASE("normalizeOr gives the fallback for a vector of length 0") {
  const Vector2 direction = oly::math::normalizeOr(Vector2{0.0f, 0.0f}, Vector2{0.0f, 1.0f});

  CHECK(direction.x == 0.0f);
  CHECK(direction.y == 1.0f);
}

TEST_CASE("perpendicular turns a quarter turn") {
  const Vector2 turned = oly::math::perpendicular(Vector2{1.0f, 2.0f});

  CHECK(turned.x == -2.0f);
  CHECK(turned.y == 1.0f);
}

TEST_CASE("rotate, directionOf and angleOf use radians") {
  const Vector2 turned = oly::math::rotate(Vector2{1.0f, 0.0f}, std::numbers::pi_v<float> / 2.0f);

  CHECK(turned.x == doctest::Approx(0.0f));
  CHECK(turned.y == doctest::Approx(1.0f));

  CHECK(oly::math::angleOf(oly::math::directionOf(0.7f)) == doctest::Approx(0.7f));
}
