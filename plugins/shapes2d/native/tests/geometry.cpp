#include "oly/shapes2d/geometry.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <numbers>

#include "oly/essentials2d/schema.generated.hpp"

static_assert(oly::shapes2d::bounds(oly::shapes2d::WorldCircle{1.0f, 2.0f, 3.0f}).maxY == 5.0f);

namespace {

  using oly::essentials2d::WorldTransform;
  using oly::shapes2d::Aabb;
  using oly::shapes2d::Box;
  using oly::shapes2d::Capsule;
  using oly::shapes2d::Circle;
  using oly::shapes2d::Obb;
  using oly::shapes2d::WorldCapsule;
  using oly::shapes2d::WorldCircle;

  constexpr float QuarterTurn = std::numbers::pi_v<float> / 2;

  void checkAabb(const Aabb& actual, float minX, float minY, float maxX, float maxY) {
    CHECK(actual.minX == minX);
    CHECK(actual.minY == minY);
    CHECK(actual.maxX == maxX);
    CHECK(actual.maxY == maxY);
  }

}

TEST_CASE("pose scales a circle by the larger absolute scale") {
  const WorldCircle circle = oly::shapes2d::pose(Circle{1.5f}, WorldTransform{3.0f, 4.0f, 1.0f, 2.0f, -5.0f});

  CHECK(circle.centerX == 3.0f);
  CHECK(circle.centerY == 4.0f);
  CHECK(circle.radius == 7.5f);
}

TEST_CASE("pose places an unrotated box") {
  const Obb box = oly::shapes2d::pose(Box{2.0f, 1.0f}, WorldTransform{10.0f, 20.0f, 0.0f, 1.0f, 1.0f});

  CHECK(box.centerX == 10.0f);
  CHECK(box.centerY == 20.0f);
  CHECK(box.halfWidth == 2.0f);
  CHECK(box.halfHeight == 1.0f);
  CHECK(box.cosine == 1.0f);
  CHECK(box.sine == 0.0f);
}

TEST_CASE("pose scales a box per axis and ignores the sign") {
  const Obb box = oly::shapes2d::pose(Box{2.0f, 4.0f}, WorldTransform{0.0f, 0.0f, 0.0f, -3.0f, 0.5f});

  CHECK(box.halfWidth == 6.0f);
  CHECK(box.halfHeight == 2.0f);
}

TEST_CASE("pose keeps the cosine and sine of a quarter turn") {
  const Obb box = oly::shapes2d::pose(Box{2.0f, 1.0f}, WorldTransform{0.0f, 0.0f, QuarterTurn, 1.0f, 1.0f});

  CHECK(box.cosine == doctest::Approx(0.0f).epsilon(1e-6));
  CHECK(box.sine == doctest::Approx(1.0f));
}

TEST_CASE("poseAxisAligned ignores the angle") {
  const Aabb box = oly::shapes2d::poseAxisAligned(Box{2.0f, 1.0f}, WorldTransform{10.0f, 20.0f, 0.7f, 2.0f, 3.0f});

  checkAabb(box, 6.0f, 17.0f, 14.0f, 23.0f);
}

TEST_CASE("pose lays an unrotated capsule on X") {
  const WorldCapsule capsule = oly::shapes2d::pose(Capsule{3.0f, 1.0f}, WorldTransform{1.0f, 2.0f, 0.0f, 2.0f, -0.5f});

  CHECK(capsule.startX == -5.0f);
  CHECK(capsule.startY == 2.0f);
  CHECK(capsule.endX == 7.0f);
  CHECK(capsule.endY == 2.0f);
  CHECK(capsule.radius == 0.5f);
}

TEST_CASE("pose turns a capsule a quarter turn") {
  const WorldCapsule capsule = oly::shapes2d::pose(Capsule{3.0f, 1.0f}, WorldTransform{0.0f, 0.0f, QuarterTurn, 1.0f, 1.0f});

  CHECK(capsule.startX == doctest::Approx(0.0f).epsilon(1e-6));
  CHECK(capsule.startY == doctest::Approx(-3.0f));
  CHECK(capsule.endX == doctest::Approx(0.0f).epsilon(1e-6));
  CHECK(capsule.endY == doctest::Approx(3.0f));
  CHECK(capsule.radius == 1.0f);
}

TEST_CASE("bounds of a circle") {
  checkAabb(oly::shapes2d::bounds(WorldCircle{1.0f, 2.0f, 3.0f}), -2.0f, -1.0f, 4.0f, 5.0f);
}

TEST_CASE("bounds of an aabb is itself") {
  checkAabb(oly::shapes2d::bounds(Aabb{-1.0f, -2.0f, 3.0f, 4.0f}), -1.0f, -2.0f, 3.0f, 4.0f);
}

TEST_CASE("bounds of an obb at a quarter turn swaps the extents") {
  checkAabb(oly::shapes2d::bounds(Obb{0.0f, 0.0f, 2.0f, 1.0f, 0.0f, 1.0f}), -1.0f, -2.0f, 1.0f, 2.0f);
}

TEST_CASE("bounds of an obb at an arbitrary angle") {
  const Aabb bounds = oly::shapes2d::bounds(oly::shapes2d::pose(Box{2.0f, 1.0f}, WorldTransform{0.0f, 0.0f, 0.5f, 1.0f, 1.0f}));

  CHECK(bounds.maxX == doctest::Approx(2.0f * std::cos(0.5f) + std::sin(0.5f)));
  CHECK(bounds.maxY == doctest::Approx(2.0f * std::sin(0.5f) + std::cos(0.5f)));
  CHECK(bounds.minX == -bounds.maxX);
  CHECK(bounds.minY == -bounds.maxY);
}

TEST_CASE("bounds of a capsule") {
  checkAabb(oly::shapes2d::bounds(WorldCapsule{-1.0f, 0.0f, 3.0f, 2.0f, 0.5f}), -1.5f, -0.5f, 3.5f, 2.5f);
}

TEST_CASE("bounds of a box holds its corners at any angle") {
  constexpr float Tolerance = 1e-5f;

  for (const float angle : {-2.5f, 7.0f, 0.3f}) {
    const Aabb bounds = oly::shapes2d::bounds(oly::shapes2d::pose(Box{2.0f, 1.0f}, WorldTransform{1.0f, -1.0f, angle, 1.0f, 1.0f}));

    for (const float signX : {-1.0f, 1.0f}) {
      for (const float signY : {-1.0f, 1.0f}) {
        const float localX = signX * 2.0f;
        const float localY = signY * 1.0f;
        const float cornerX = 1.0f + localX * std::cos(angle) - localY * std::sin(angle);
        const float cornerY = -1.0f + localX * std::sin(angle) + localY * std::cos(angle);

        CHECK(cornerX >= bounds.minX - Tolerance);
        CHECK(cornerX <= bounds.maxX + Tolerance);
        CHECK(cornerY >= bounds.minY - Tolerance);
        CHECK(cornerY <= bounds.maxY + Tolerance);
      }
    }
  }
}

static_assert(oly::shapes2d::contains(oly::shapes2d::Aabb{0.0f, 0.0f, 1.0f, 1.0f}, 1.0f, 0.5f));

TEST_CASE("contains a point in a circle") {
  const WorldCircle circle{0.0f, 0.0f, 2.0f};

  CHECK(oly::shapes2d::contains(circle, 1.0f, 1.0f));
  CHECK(oly::shapes2d::contains(circle, 2.0f, 0.0f));
  CHECK(oly::shapes2d::contains(circle, 0.0f, -2.0f));
  CHECK_FALSE(oly::shapes2d::contains(circle, 1.5f, 1.5f));
}

TEST_CASE("contains a point in an aabb") {
  const Aabb box{-1.0f, -2.0f, 3.0f, 4.0f};

  CHECK(oly::shapes2d::contains(box, 0.0f, 0.0f));
  CHECK(oly::shapes2d::contains(box, 3.0f, 4.0f));
  CHECK(oly::shapes2d::contains(box, -1.0f, 0.0f));
  CHECK_FALSE(oly::shapes2d::contains(box, 3.5f, 0.0f));
}

TEST_CASE("contains a point in an obb at an exact quarter turn") {
  const Obb box{1.0f, 1.0f, 2.0f, 1.0f, 0.0f, 1.0f};

  CHECK(oly::shapes2d::contains(box, 1.0f, 2.5f));
  CHECK(oly::shapes2d::contains(box, 1.0f, 3.0f));
  CHECK(oly::shapes2d::contains(box, 2.0f, 1.0f));
  CHECK_FALSE(oly::shapes2d::contains(box, 2.5f, 1.0f));
  CHECK_FALSE(oly::shapes2d::contains(box, 1.0f, 3.5f));
}

TEST_CASE("contains a point in a capsule") {
  const WorldCapsule capsule{-2.0f, 0.0f, 2.0f, 0.0f, 1.0f};

  CHECK(oly::shapes2d::contains(capsule, 0.0f, 0.5f));
  CHECK(oly::shapes2d::contains(capsule, 3.0f, 0.0f));
  CHECK(oly::shapes2d::contains(capsule, 0.0f, 1.0f));
  CHECK_FALSE(oly::shapes2d::contains(capsule, 2.8f, 0.8f));
}

TEST_CASE("contains only its own point when a shape is degenerate") {
  const WorldCircle circle{1.0f, 1.0f, 0.0f};
  const WorldCapsule capsule{1.0f, 1.0f, 1.0f, 1.0f, 0.0f};
  const Obb box{1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f};

  CHECK(oly::shapes2d::contains(circle, 1.0f, 1.0f));
  CHECK(oly::shapes2d::contains(capsule, 1.0f, 1.0f));
  CHECK(oly::shapes2d::contains(box, 1.0f, 1.0f));
  CHECK_FALSE(oly::shapes2d::contains(circle, 1.0f, 1.5f));
  CHECK_FALSE(oly::shapes2d::contains(capsule, 1.0f, 1.5f));
  CHECK_FALSE(oly::shapes2d::contains(box, 1.0f, 1.5f));
}
