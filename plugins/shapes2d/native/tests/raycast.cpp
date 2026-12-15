#include <doctest/doctest.h>

#include <numbers>
#include <optional>

#include "oly/shapes2d/geometry.hpp"

namespace {
  using oly::shapes2d::Aabb;
  using oly::shapes2d::Obb;
  using oly::shapes2d::Ray;
  using oly::shapes2d::RayHit;
  using oly::shapes2d::WorldCapsule;
  using oly::shapes2d::WorldCircle;

  constexpr float Diagonal = std::numbers::sqrt2_v<float> / 2;
  constexpr float Root2 = std::numbers::sqrt2_v<float>;

  void checkHit(const std::optional<RayHit>& hit, float distance, float normalX, float normalY) {
    REQUIRE(hit.has_value());
    CHECK(hit->distance == doctest::Approx(distance));
    CHECK(hit->normalX == doctest::Approx(normalX));
    CHECK(hit->normalY == doctest::Approx(normalY));
  }

  void checkMiss(const std::optional<RayHit>& hit) {
    CHECK_FALSE(hit.has_value());
  }
}

TEST_CASE("raycast hits a circle from each side") {
  const WorldCircle circle{0.0f, 0.0f, 1.0f};

  checkHit(oly::shapes2d::raycast(Ray{-5.0f, 0.0f, 1.0f, 0.0f}, 10.0f, circle), 4.0f, -1.0f, 0.0f);
  checkHit(oly::shapes2d::raycast(Ray{5.0f, 0.0f, -1.0f, 0.0f}, 10.0f, circle), 4.0f, 1.0f, 0.0f);
  checkHit(oly::shapes2d::raycast(Ray{0.0f, -5.0f, 0.0f, 1.0f}, 10.0f, circle), 4.0f, 0.0f, -1.0f);
  checkHit(oly::shapes2d::raycast(Ray{0.0f, 5.0f, 0.0f, -1.0f}, 10.0f, circle), 4.0f, 0.0f, 1.0f);
}

TEST_CASE("raycast misses, grazes and stops at maxDistance on a circle") {
  const WorldCircle circle{0.0f, 0.0f, 1.0f};

  checkMiss(oly::shapes2d::raycast(Ray{-5.0f, 2.0f, 1.0f, 0.0f}, 10.0f, circle));
  checkHit(oly::shapes2d::raycast(Ray{-5.0f, 1.0f, 1.0f, 0.0f}, 10.0f, circle), 5.0f, 0.0f, 1.0f);
  checkHit(oly::shapes2d::raycast(Ray{-5.0f, 0.0f, 1.0f, 0.0f}, 4.0f, circle), 4.0f, -1.0f, 0.0f);
  checkMiss(oly::shapes2d::raycast(Ray{-5.0f, 0.0f, 1.0f, 0.0f}, 3.99f, circle));
  checkMiss(oly::shapes2d::raycast(Ray{-5.0f, 0.0f, -1.0f, 0.0f}, 10.0f, circle));
}

TEST_CASE("a ray from inside or on the boundary does not hit") {
  const WorldCircle circle{0.0f, 0.0f, 1.0f};
  const Aabb aabb{-1.0f, -1.0f, 1.0f, 1.0f};
  const Obb obb{0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f};
  const WorldCapsule capsule{-2.0f, 0.0f, 2.0f, 0.0f, 1.0f};

  checkMiss(oly::shapes2d::raycast(Ray{0.0f, 0.0f, 1.0f, 0.0f}, 10.0f, circle));
  checkMiss(oly::shapes2d::raycast(Ray{0.0f, 0.0f, 1.0f, 0.0f}, 10.0f, aabb));
  checkMiss(oly::shapes2d::raycast(Ray{0.0f, 0.0f, 1.0f, 0.0f}, 10.0f, obb));
  checkMiss(oly::shapes2d::raycast(Ray{0.0f, 0.0f, 1.0f, 0.0f}, 10.0f, capsule));

  checkMiss(oly::shapes2d::raycast(Ray{1.0f, 0.0f, -1.0f, 0.0f}, 10.0f, circle));
  checkMiss(oly::shapes2d::raycast(Ray{-1.0f, 0.0f, 1.0f, 0.0f}, 10.0f, aabb));
  checkMiss(oly::shapes2d::raycast(Ray{-1.0f, 0.0f, 1.0f, 0.0f}, 10.0f, obb));
  checkMiss(oly::shapes2d::raycast(Ray{-3.0f, 0.0f, 1.0f, 0.0f}, 10.0f, capsule));
}

TEST_CASE("raycast on a zero-radius circle and a zero-length capsule") {
  checkHit(oly::shapes2d::raycast(Ray{-5.0f, 0.0f, 1.0f, 0.0f}, 10.0f, WorldCircle{0.0f, 0.0f, 0.0f}), 5.0f, -1.0f, 0.0f);
  checkHit(oly::shapes2d::raycast(Ray{-5.0f, 0.0f, 1.0f, 0.0f}, 10.0f, WorldCapsule{0.0f, 0.0f, 0.0f, 0.0f, 1.0f}), 4.0f, -1.0f, 0.0f);
}

TEST_CASE("raycast hits an aabb from each side, along an edge and at a corner") {
  const Aabb box{-1.0f, -1.0f, 1.0f, 1.0f};

  checkHit(oly::shapes2d::raycast(Ray{-5.0f, 0.0f, 1.0f, 0.0f}, 10.0f, box), 4.0f, -1.0f, 0.0f);
  checkHit(oly::shapes2d::raycast(Ray{5.0f, 0.0f, -1.0f, 0.0f}, 10.0f, box), 4.0f, 1.0f, 0.0f);
  checkHit(oly::shapes2d::raycast(Ray{0.0f, -5.0f, 0.0f, 1.0f}, 10.0f, box), 4.0f, 0.0f, -1.0f);
  checkHit(oly::shapes2d::raycast(Ray{0.0f, 5.0f, 0.0f, -1.0f}, 10.0f, box), 4.0f, 0.0f, 1.0f);
  checkHit(oly::shapes2d::raycast(Ray{-5.0f, 1.0f, 1.0f, 0.0f}, 10.0f, box), 4.0f, -1.0f, 0.0f);
  checkHit(oly::shapes2d::raycast(Ray{-3.0f, -3.0f, Diagonal, Diagonal}, 10.0f, box), 2.0f * Root2, -1.0f, 0.0f);
}

TEST_CASE("raycast hits a rotated obb") {
  const Obb quarterTurn{0.0f, 0.0f, 2.0f, 1.0f, 0.0f, 1.0f};
  const Obb eighthTurn{0.0f, 0.0f, 1.0f, 1.0f, Diagonal, Diagonal};

  checkHit(oly::shapes2d::raycast(Ray{-5.0f, 0.0f, 1.0f, 0.0f}, 10.0f, quarterTurn), 4.0f, -1.0f, 0.0f);
  checkHit(oly::shapes2d::raycast(Ray{0.0f, 5.0f, 0.0f, -1.0f}, 10.0f, quarterTurn), 3.0f, 0.0f, 1.0f);
  checkHit(oly::shapes2d::raycast(Ray{-5.0f, -5.0f, Diagonal, Diagonal}, 10.0f, eighthTurn), 5.0f * Root2 - 1.0f, -Diagonal, -Diagonal);
}

TEST_CASE("raycast hits a capsule on its side and on its end circles") {
  const WorldCapsule horizontal{-2.0f, 0.0f, 2.0f, 0.0f, 1.0f};
  const WorldCapsule vertical{0.0f, -2.0f, 0.0f, 2.0f, 1.0f};

  checkHit(oly::shapes2d::raycast(Ray{0.0f, 5.0f, 0.0f, -1.0f}, 10.0f, horizontal), 4.0f, 0.0f, 1.0f);
  checkHit(oly::shapes2d::raycast(Ray{5.0f, 0.0f, -1.0f, 0.0f}, 10.0f, horizontal), 2.0f, 1.0f, 0.0f);
  checkHit(oly::shapes2d::raycast(Ray{5.0f, 0.5f, -1.0f, 0.0f}, 10.0f, horizontal), 3.0f - std::sqrt(0.75f), std::sqrt(0.75f), 0.5f);
  checkHit(oly::shapes2d::raycast(Ray{2.0f, 5.0f, 0.0f, -1.0f}, 10.0f, horizontal), 4.0f, 0.0f, 1.0f);
  checkMiss(oly::shapes2d::raycast(Ray{0.0f, 5.0f, 1.0f, 0.0f}, 10.0f, horizontal));
  checkHit(oly::shapes2d::raycast(Ray{5.0f, 0.0f, -1.0f, 0.0f}, 10.0f, vertical), 4.0f, 1.0f, 0.0f);
}

TEST_CASE("raycast hits a circle far from the origin where it starts") {
  const std::optional<RayHit> hit = oly::shapes2d::raycast(Ray{0.0f, 0.0f, 1.0f, 0.0f}, 2000.0f, WorldCircle{1000.33f, 0.0f, 0.33f});

  REQUIRE(hit.has_value());
  CHECK(hit->distance == doctest::Approx(1000.0f).epsilon(1.0e-6));
  CHECK(hit->normalX == doctest::Approx(-1.0f).epsilon(1.0e-3));
  CHECK(hit->normalY == doctest::Approx(0.0f));
}

TEST_CASE("raycast misses a circle far from the origin by a small margin") {
  checkMiss(oly::shapes2d::raycast(Ray{0.0f, 0.0f, 1.0f, 0.0f}, 2000.0f, WorldCircle{1000.0f, 0.34f, 0.33f}));
  checkMiss(oly::shapes2d::raycast(Ray{0.0f, 0.0f, 1.0f, 0.0f}, 2000.0f, WorldCircle{1000.0f, 0.35f, 0.33f}));
}

TEST_CASE("raycast hits a capsule end cap far from the origin where it starts") {
  const std::optional<RayHit> hit = oly::shapes2d::raycast(Ray{0.0f, 0.0f, 1.0f, 0.0f}, 2000.0f, WorldCapsule{1000.33f, 0.0f, 1010.33f, 0.0f, 0.33f});

  REQUIRE(hit.has_value());
  CHECK(hit->distance == doctest::Approx(1000.0f).epsilon(1.0e-6));
  CHECK(hit->normalX == doctest::Approx(-1.0f).epsilon(1.0e-3));
  CHECK(hit->normalY == doctest::Approx(0.0f));
}
