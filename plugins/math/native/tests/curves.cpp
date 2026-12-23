#include "oly/math/curves.hpp"

#include <doctest/doctest.h>

#include <bit>
#include <cstdint>
#include <numbers>

#include "oly/math/schema.generated.hpp"

namespace {

  using oly::math::Vector2;
  using oly::math::Vector3;

  constexpr float Pi = std::numbers::pi_v<float>;

  uint32_t bitsOf(float value) {
    return std::bit_cast<uint32_t>(value);
  }

}

TEST_CASE("mix interpolates without clamping the amount") {
  CHECK(bitsOf(oly::math::mix(0.1f, 0.7f, 0.3f)) == 0x3e8f5c29u);
  CHECK(oly::math::mix(0.0f, 10.0f, 1.5f) == 15.0f);
}

TEST_CASE("mix of a Vector2 is the mix of each field") {
  const Vector2 from{0.1f, -2.0f};
  const Vector2 to{0.7f, 5.0f};

  const Vector2 mixed = oly::math::mix(from, to, 0.3f);

  CHECK(bitsOf(mixed.x) == bitsOf(oly::math::mix(from.x, to.x, 0.3f)));
  CHECK(bitsOf(mixed.y) == bitsOf(oly::math::mix(from.y, to.y, 0.3f)));
}

TEST_CASE("mix of a Vector3 gives fixed bits") {
  const Vector3 mixed = oly::math::mix(Vector3{0.3f, -0.7f, 1.9f}, Vector3{1.1f, 0.9f, -0.4f}, 0.3f);

  CHECK(bitsOf(mixed.x) == 0x3f0a3d71u);
  CHECK(bitsOf(mixed.y) == 0xbe6147aeu);
  CHECK(bitsOf(mixed.z) == 0x3f9ae148u);
}

TEST_CASE("smoothstep rises or falls with the order of its edges") {
  CHECK(bitsOf(oly::math::smoothstep(0.2f, 0.9f, 0.45f)) == 0x3e954568u);
  CHECK(bitsOf(oly::math::smoothstep(0.9f, 0.2f, 0.45f)) == 0x3f355d4bu);
  CHECK(oly::math::smoothstep(0.2f, 0.9f, -1.0f) == 0.0f);
  CHECK(oly::math::smoothstep(0.2f, 0.9f, 2.0f) == 1.0f);
}

TEST_CASE("wrapAngle brings an angle of any number of turns to -pi..pi") {
  CHECK(bitsOf(oly::math::wrapAngle(10.0f)) == 0xc0243f6cu);
  CHECK(bitsOf(oly::math::wrapAngle(-100.0f)) == 0x3f07ed80u);
}

TEST_CASE("turnTowards turns by the shortest way and never passes the target") {
  CHECK(bitsOf(oly::math::turnTowards(3.0f, -3.0f, 0.1f)) == 0x40466666u);
  CHECK(oly::math::wrapAngle(oly::math::turnTowards(3.0f, -3.0f, 1.0f)) == doctest::Approx(-3.0f));
  CHECK(oly::math::wrapAngle(oly::math::turnTowards(3.0f + 4.0f * Pi, -3.0f, 1.0f)) == doctest::Approx(-3.0f));
  CHECK(oly::math::turnTowards(3.0f, -3.0f, 0.0f) == 3.0f);
}

TEST_CASE("saturate clamps to 0..1") {
  CHECK(oly::math::saturate(-1.0f) == 0.0f);
  CHECK(oly::math::saturate(0.5f) == 0.5f);
  CHECK(oly::math::saturate(2.0f) == 1.0f);
}

TEST_CASE("approach is the fraction covered in one step") {
  CHECK(oly::math::approach(0.0f, 1.0f) == 0.0f);
  CHECK(oly::math::approach(2.0f, 0.5f) == doctest::Approx(0.632121f));
}

TEST_CASE("moveTowards stops exactly at the target") {
  CHECK(bitsOf(oly::math::moveTowards(0.1f, 0.7f, 0.2f)) == 0x3e99999au);
  CHECK(oly::math::moveTowards(0.7f, 0.1f, 0.2f) == 0.5f);
  CHECK(oly::math::moveTowards(0.1f, 0.7f, 1.0f) == 0.7f);
  CHECK(oly::math::moveTowards(0.1f, 0.7f, 0.0f) == 0.1f);
}

TEST_CASE("wrap keeps low and leaves out high") {
  CHECK(bitsOf(oly::math::wrap(-10.3f, 0.0f, 640.0f)) == 0x441d6ccdu);
  CHECK(bitsOf(oly::math::wrap(7.9f, -1.5f, 2.5f)) == 0xbdcccd00u);
  CHECK(oly::math::wrap(640.0f, 0.0f, 640.0f) == 0.0f);
  CHECK(oly::math::wrap(-1e-6f, 0.0f, 640.0f) == 0.0f);
}

TEST_CASE("fraction and remap do not clamp") {
  CHECK(bitsOf(oly::math::fraction(0.2f, 0.9f, 0.45f)) == 0x3eb6db6du);
  CHECK(oly::math::fraction(0.0f, 10.0f, 15.0f) == 1.5f);
  CHECK(bitsOf(oly::math::remap(0.45f, 0.2f, 0.9f, 80.0f, 200.0f)) == 0x42f5b6dbu);
}
