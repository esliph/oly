#include "oly/crowd2d/flocking.hpp"

#include <doctest/doctest.h>

#include <bit>
#include <cstdint>

namespace {

  using oly::crowd2d::Flock;
  using oly::crowd2d::separation;
  using oly::math::Vector2;

  void checkBits(const Vector2& vector, uint32_t x, uint32_t y) {
    CHECK(std::bit_cast<uint32_t>(vector.x) == x);
    CHECK(std::bit_cast<uint32_t>(vector.y) == y);
  }

  void checkExactly(const Vector2& vector, float x, float y) {
    CHECK(vector.x == x);
    CHECK(vector.y == y);
  }

}

TEST_CASE("separation has the same bits on every environment") {
  checkBits(separation({0.3f, -0.7f}, {4.1f, -2.3f}, 10.0f), 0xbf0aa89e, 0x3e6987c7);
}

TEST_CASE("separation falls in a straight line from 1 to 0 at the reach") {
  checkExactly(separation({0.0f, 0.0f}, {5.0f, 0.0f}, 10.0f), -0.5f, 0.0f);
  checkExactly(separation({0.0f, 0.0f}, {10.0f, 0.0f}, 10.0f), 0.0f, 0.0f);
  checkExactly(separation({0.0f, 0.0f}, {0.0f, 25.0f}, 10.0f), 0.0f, 0.0f);
}

TEST_CASE("two agents at the same point do not push each other") {
  checkExactly(separation({3.0f, 4.0f}, {3.0f, 4.0f}, 10.0f), 0.0f, 0.0f);
}

TEST_CASE("separation works for very small and very large distances") {
  checkExactly(separation({1e-30f, 0.0f}, {0.0f, 0.0f}, 10.0f), 1.0f, 0.0f);

  const Vector2 push = separation({3e30f, 4e30f}, {0.0f, 0.0f}, 1e31f);

  CHECK(push.x == doctest::Approx(0.3f));
  CHECK(push.y == doctest::Approx(0.4f));
}

TEST_CASE("a flock adds up its neighbours with the same bits on every environment") {
  Flock flock({0.3f, -0.7f}, {1.1f, 0.9f}, 10.0f);

  flock.add({4.1f, -2.3f}, {-0.6f, 2.7f});
  flock.add({-1.9f, 3.3f}, {1.7f, -0.2f});
  flock.add({20.3f, 5.1f}, {0.4f, 0.8f});

  checkBits(flock.separation(), 0xbe8f3705, 0xbe7e1d5d);
  checkBits(flock.alignment(), 0xbf19999a, 0x3e4ccccf);
  checkBits(flock.cohesion(), 0x40e66667, 0x402eeeef);

  CHECK(flock.count() == 3);
}

TEST_CASE("a flock with no neighbour gives zero") {
  const Flock flock({0.3f, -0.7f}, {1.1f, 0.9f}, 10.0f);

  checkExactly(flock.separation(), 0.0f, 0.0f);
  checkExactly(flock.alignment(), 0.0f, 0.0f);
  checkExactly(flock.cohesion(), 0.0f, 0.0f);

  CHECK(flock.count() == 0);
}

TEST_CASE("cohesion stays exact far from the origin") {
  Flock flock({8388608.0f, 0.0f}, {0.0f, 0.0f}, 10.0f);

  for (uint32_t neighbour = 0; neighbour < 32; ++neighbour) {
    flock.add({8388610.0f, 0.0f}, {0.0f, 0.0f});
  }

  CHECK(flock.cohesion().x == 2.0f);
}
