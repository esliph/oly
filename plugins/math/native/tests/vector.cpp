#include "oly/math/vector.hpp"

#include <doctest/doctest.h>

#include <array>
#include <bit>
#include <cstdint>
#include <numbers>

#include "oly/math/schema.generated.hpp"

namespace {

  using oly::math::Vector2;
  using oly::math::Vector3;

  constexpr Vector2 Sample{0.3f, -0.7f};
  constexpr Vector2 Far{4.1f, -2.3f};
  constexpr Vector3 SpatialSample{0.3f, -0.7f, 1.9f};
  constexpr Vector3 SpatialFar{1.1f, 0.9f, -0.4f};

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
  static_assert(!IsAccepted<Vector3>);

  uint32_t bitsOf(float value) {
    return std::bit_cast<uint32_t>(value);
  }

  std::array<uint32_t, 3> bitsOf(const Vector3& vector) {
    return {bitsOf(vector.x), bitsOf(vector.y), bitsOf(vector.z)};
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

TEST_CASE("distance and distanceSquared give fixed bits") {
  CHECK(bitsOf(oly::math::distanceSquared(Sample, Far)) == 0x41880000u);
  CHECK(bitsOf(oly::math::distance(Sample, Far)) == 0x4083f07bu);
}

TEST_CASE("moveTowards goes in a straight line and stops exactly at the target") {
  const Vector2 moved = oly::math::moveTowards(Sample, Far, 1.5f);
  const Vector2 arrived = oly::math::moveTowards(Sample, Far, 100.0f);
  const Vector2 still = oly::math::moveTowards(Sample, Sample, 0.0f);

  CHECK(bitsOf(moved.x) == 0x3fd75aa0u);
  CHECK(bitsOf(moved.y) == 0xbfa41b60u);
  CHECK(arrived.x == Far.x);
  CHECK(arrived.y == Far.y);
  CHECK(still.x == Sample.x);
  CHECK(still.y == Sample.y);
}

TEST_CASE("moveTowards survives a distance squared out of the range of a float") {
  const Vector2 moved = oly::math::moveTowards(Vector2{0.0f, 0.0f}, Vector2{3e30f, 4e30f}, 5.0f);

  CHECK(moved.x == 3.0f);
  CHECK(moved.y == 4.0f);
}

TEST_CASE("the Vector3 operators give fixed bits") {
  CHECK(bitsOf(SpatialSample + SpatialFar) == std::array{0x3fb33334u, 0x3e4cccccu, 0x3fc00000u});
  CHECK(bitsOf(SpatialSample - SpatialFar) == std::array{0xbf4ccccdu, 0xbfccccccu, 0x40133333u});
  CHECK(bitsOf(SpatialSample * 1.7f) == std::array{0x3f028f5du, 0xbf9851ecu, 0x404eb852u});
}

TEST_CASE("dot and cross of a Vector3 give fixed bits") {
  CHECK(bitsOf(oly::math::dot(SpatialSample, SpatialFar)) == 0xbf87ae14u);
  CHECK(bitsOf(oly::math::cross(SpatialSample, SpatialFar)) == std::array{0xbfb70a3du, 0x400d70a4u, 0x3f851eb8u});
}

TEST_CASE("cross is right-handed") {
  const Vector3 up = oly::math::cross(Vector3{1.0f, 0.0f, 0.0f}, Vector3{0.0f, 1.0f, 0.0f});

  CHECK(up.x == 0.0f);
  CHECK(up.y == 0.0f);
  CHECK(up.z == 1.0f);
}

TEST_CASE("length and normalize of a Vector3 give fixed bits") {
  CHECK(bitsOf(oly::math::length(SpatialSample)) == 0x40030136u);
  CHECK(bitsOf(oly::math::normalize(SpatialSample)) == std::array{0x3e1613b8u, 0xbeaf1701u, 0x3f6d9f38u});
}

TEST_CASE("length and normalize of a Vector3 survive squares out of the range of a float") {
  const Vector3 unit = oly::math::normalize(Vector3{1e-22f, 0.0f, 0.0f});

  CHECK(unit.x == 1.0f);
  CHECK(unit.y == 0.0f);
  CHECK(unit.z == 0.0f);

  CHECK(oly::math::length(Vector3{2e30f, 3e30f, 6e30f}) == doctest::Approx(7e30f));
}
