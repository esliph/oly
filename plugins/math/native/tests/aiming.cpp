#include "oly/math/aiming.hpp"

#include <doctest/doctest.h>

#include <bit>
#include <cstdint>
#include <optional>

#include "oly/math/random.hpp"
#include "oly/math/schema.generated.hpp"
#include "oly/math/vector.hpp"

namespace {

  using oly::math::interceptTime;
  using oly::math::Random;
  using oly::math::Vector2;

  constexpr int Cases = 1000;

  // A longer flight loses the relative precision the sweep asks for.
  constexpr float LongestTime = 100.0f;

  uint32_t bitsOf(std::optional<float> time) {
    REQUIRE(time.has_value());

    return std::bit_cast<uint32_t>(*time);
  }

}

TEST_CASE("interceptTime gives fixed bits") {
  CHECK(bitsOf(interceptTime({300.0f, 0.0f}, {0.0f, 200.0f}, 600.0f)) == 0x3f07c3b6u);
  CHECK(bitsOf(interceptTime({30.3f, -70.7f}, {-11.1f, 42.9f}, 90.5f)) == 0x3f12e3a4u);
}

TEST_CASE("interceptTime gives the first of the hits") {
  CHECK(interceptTime({300.0f, 400.0f}, {0.0f, 0.0f}, 100.0f) == 5.0f);
  CHECK(bitsOf(interceptTime({300.0f, 0.0f}, {-900.0f, 0.0f}, 500.0f)) == 0x3e5b6db7u);
}

TEST_CASE("interceptTime of a target as fast as the projectile hits only while it closes") {
  CHECK(interceptTime({300.0f, 0.0f}, {-3.0f, 4.0f}, 5.0f) == 50.0f);
  CHECK_FALSE(interceptTime({300.0f, 0.0f}, {3.0f, 4.0f}, 5.0f).has_value());
  CHECK_FALSE(interceptTime({300.0f, 0.0f}, {0.0f, 5.0f}, 5.0f).has_value());
}

TEST_CASE("interceptTime gives nothing for a faster target that moves away") {
  CHECK_FALSE(interceptTime({300.0f, 0.0f}, {600.0f, 0.0f}, 500.0f).has_value());
}

TEST_CASE("interceptTime is 0 when the shooter is on the target") {
  CHECK(interceptTime({0.0f, 0.0f}, {1.0f, 1.0f}, 5.0f) == 0.0f);
}

TEST_CASE("the projectile meets the target at every time interceptTime gives") {
  Random random{42};
  int hits = 0;

  for (int index = 0; index < Cases; ++index) {
    const Vector2 offset = oly::math::between(random, {-500.0f, -500.0f}, {500.0f, 500.0f});
    const Vector2 targetVelocity = oly::math::between(random, {-300.0f, -300.0f}, {300.0f, 300.0f});
    const float projectileSpeed = oly::math::between(random, 1.0f, 600.0f);

    const std::optional<float> time = interceptTime(offset, targetVelocity, projectileSpeed);

    if (!time || *time >= LongestTime) {
      continue;
    }

    ++hits;

    const float reached = oly::math::length(offset + targetVelocity * *time);

    CAPTURE(index);
    CHECK(reached == doctest::Approx(projectileSpeed * *time).epsilon(1e-4));
  }

  CHECK(hits > 0);
}
