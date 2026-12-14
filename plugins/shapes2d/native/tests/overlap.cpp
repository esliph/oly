#include <doctest/doctest.h>

#include "oly/shapes2d/geometry.hpp"

static_assert(oly::shapes2d::overlaps(oly::shapes2d::WorldCircle{0.0f, 0.0f, 1.0f}, oly::shapes2d::WorldCircle{2.0f, 0.0f, 1.0f}));

namespace {
  using oly::shapes2d::Aabb;
  using oly::shapes2d::Obb;
  using oly::shapes2d::WorldCapsule;
  using oly::shapes2d::WorldCircle;

  void checkOverlapInBothOrders(const auto& first, const auto& second, bool expected) {
    CHECK(oly::shapes2d::overlaps(first, second) == expected);
    CHECK(oly::shapes2d::overlaps(second, first) == expected);
  }
}

TEST_CASE("overlaps circle and circle") {
  const WorldCircle circle{0.0f, 0.0f, 1.0f};

  checkOverlapInBothOrders(circle, WorldCircle{3.0f, 0.0f, 1.0f}, false);
  checkOverlapInBothOrders(circle, WorldCircle{2.0f, 0.0f, 1.0f}, true);
  checkOverlapInBothOrders(circle, WorldCircle{1.5f, 0.0f, 1.0f}, true);
  checkOverlapInBothOrders(circle, WorldCircle{0.25f, 0.0f, 0.5f}, true);
}

TEST_CASE("overlaps circle and aabb") {
  const Aabb box{-1.0f, -1.0f, 1.0f, 1.0f};

  checkOverlapInBothOrders(box, WorldCircle{3.0f, 0.0f, 1.0f}, false);
  checkOverlapInBothOrders(box, WorldCircle{1.8f, 1.8f, 1.0f}, false);
  checkOverlapInBothOrders(box, WorldCircle{2.0f, 0.0f, 1.0f}, true);
  checkOverlapInBothOrders(box, WorldCircle{1.0f, 1.0f, 0.0f}, true);
  checkOverlapInBothOrders(box, WorldCircle{1.5f, 0.0f, 1.0f}, true);
  checkOverlapInBothOrders(box, WorldCircle{0.0f, 0.0f, 0.5f}, true);
  checkOverlapInBothOrders(box, WorldCircle{0.0f, 0.0f, 5.0f}, true);
}

TEST_CASE("overlaps circle and obb") {
  const Obb box{0.0f, 0.0f, 2.0f, 1.0f, 0.0f, 1.0f};

  checkOverlapInBothOrders(box, WorldCircle{0.0f, 3.5f, 1.0f}, false);
  checkOverlapInBothOrders(box, WorldCircle{0.0f, 3.0f, 1.0f}, true);
  checkOverlapInBothOrders(box, WorldCircle{2.0f, 0.0f, 1.0f}, true);
  checkOverlapInBothOrders(box, WorldCircle{0.0f, 2.5f, 1.0f}, true);
  checkOverlapInBothOrders(box, WorldCircle{0.0f, 0.0f, 0.5f}, true);
}

TEST_CASE("overlaps circle and capsule") {
  const WorldCapsule capsule{-2.0f, 0.0f, 2.0f, 0.0f, 1.0f};

  checkOverlapInBothOrders(capsule, WorldCircle{0.0f, 3.0f, 1.0f}, false);
  checkOverlapInBothOrders(capsule, WorldCircle{0.0f, 2.0f, 1.0f}, true);
  checkOverlapInBothOrders(capsule, WorldCircle{4.0f, 0.0f, 1.0f}, true);
  checkOverlapInBothOrders(capsule, WorldCircle{3.0f, 0.5f, 1.0f}, true);
  checkOverlapInBothOrders(capsule, WorldCircle{0.0f, 0.0f, 0.5f}, true);
}

TEST_CASE("overlaps capsule and capsule") {
  const WorldCapsule capsule{-2.0f, 0.0f, 2.0f, 0.0f, 1.0f};

  checkOverlapInBothOrders(capsule, WorldCapsule{-2.0f, 3.0f, 2.0f, 3.0f, 1.0f}, false);
  checkOverlapInBothOrders(capsule, WorldCapsule{4.5f, 0.0f, 8.0f, 0.0f, 1.0f}, false);
  checkOverlapInBothOrders(capsule, WorldCapsule{-2.0f, 2.0f, 2.0f, 2.0f, 1.0f}, true);
  checkOverlapInBothOrders(capsule, WorldCapsule{4.0f, 0.0f, 8.0f, 0.0f, 1.0f}, true);
  checkOverlapInBothOrders(capsule, WorldCapsule{0.0f, 1.5f, 0.0f, 1.5f, 0.5f}, true);
  checkOverlapInBothOrders(capsule, WorldCapsule{0.0f, -3.0f, 0.0f, 3.0f, 0.5f}, true);
  checkOverlapInBothOrders(capsule, WorldCapsule{1.0f, 0.0f, 5.0f, 0.0f, 1.0f}, true);
  checkOverlapInBothOrders(capsule, WorldCapsule{-1.0f, 0.0f, 1.0f, 0.0f, 0.5f}, true);
}
