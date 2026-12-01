#include <doctest/doctest.h>

#include <cmath>
#include <numbers>
#include <string>

#include "components.hpp"
#include "fixture.hpp"
#include "oly/ecs/diagnostics.hpp"

using oly::ecs::Entity;

namespace {
  const float QuarterSine = std::sin(std::numbers::pi_v<float> / 4);
  const float QuarterCosine = std::cos(std::numbers::pi_v<float> / 4);

  // 90 degrees about z.
  oly::essentials3d::Rotation quarterTurnAboutZ() {
    return oly::essentials3d::Rotation{0, 0, QuarterSine, QuarterCosine};
  }
}

TEST_CASE("an entity with Position gets WorldTransform in the same spawn") {
  Fixture fixture;
  const uint32_t archetypesBefore = oly::ecs::archetypeCount(fixture.world);

  const Entity entity = fixture.world.spawn(oly::essentials3d::Position{3, 4, 5});

  CHECK(fixture.world.has<oly::essentials3d::WorldTransform>(entity));
  CHECK(oly::ecs::archetypeCount(fixture.world) == archetypesBefore + 1);
  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a root's WorldTransform copies its locals, with identity rotation and unit scale when missing") {
  Fixture fixture;
  const Entity plain = fixture.world.spawn(oly::essentials3d::Position{3, 4, 5});
  const Entity full = fixture.world.spawn(oly::essentials3d::Position{1, 2, 3}, quarterTurnAboutZ(), oly::essentials3d::Scale{2, 3, 4});

  fixture.step();

  const oly::essentials3d::WorldTransform& plainWorld = fixture.world.get<oly::essentials3d::WorldTransform>(plain);
  CHECK(plainWorld.x == doctest::Approx(3));
  CHECK(plainWorld.y == doctest::Approx(4));
  CHECK(plainWorld.z == doctest::Approx(5));
  CHECK(plainWorld.rotationX == doctest::Approx(0));
  CHECK(plainWorld.rotationY == doctest::Approx(0));
  CHECK(plainWorld.rotationZ == doctest::Approx(0));
  CHECK(plainWorld.rotationW == doctest::Approx(1));
  CHECK(plainWorld.scaleX == doctest::Approx(1));
  CHECK(plainWorld.scaleY == doctest::Approx(1));
  CHECK(plainWorld.scaleZ == doctest::Approx(1));

  const oly::essentials3d::WorldTransform& fullWorld = fixture.world.get<oly::essentials3d::WorldTransform>(full);
  CHECK(fullWorld.z == doctest::Approx(3));
  CHECK(fullWorld.rotationZ == doctest::Approx(QuarterSine));
  CHECK(fullWorld.rotationW == doctest::Approx(QuarterCosine));
  CHECK(fullWorld.scaleX == doctest::Approx(2));
  CHECK(fullWorld.scaleY == doctest::Approx(3));
  CHECK(fullWorld.scaleZ == doctest::Approx(4));
  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("quaternion composition: two 90° turns about z equal one 180° turn") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0}, quarterTurnAboutZ());
  const Entity child = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0}, quarterTurnAboutZ(), oly::essentials3d::Parent{parent});

  fixture.step();

  const oly::essentials3d::WorldTransform& world = fixture.world.get<oly::essentials3d::WorldTransform>(child);
  CHECK(world.rotationX == doctest::Approx(0).epsilon(1e-5));
  CHECK(world.rotationY == doctest::Approx(0).epsilon(1e-5));
  CHECK(world.rotationZ == doctest::Approx(1));
  CHECK(world.rotationW == doctest::Approx(0).epsilon(1e-5));
  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a child's position is rotated by the parent's quaternion") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials3d::Position{10, 0, 0}, quarterTurnAboutZ(), oly::essentials3d::Scale{2, 2, 2});
  const Entity child = fixture.world.spawn(oly::essentials3d::Position{1, 0, 0}, oly::essentials3d::Scale{3, 1, 1}, oly::essentials3d::Parent{parent});

  fixture.step();

  const oly::essentials3d::WorldTransform& world = fixture.world.get<oly::essentials3d::WorldTransform>(child);
  CHECK(world.x == doctest::Approx(10));
  CHECK(world.y == doctest::Approx(2));
  CHECK(world.z == doctest::Approx(0));
  CHECK(world.scaleX == doctest::Approx(6));
  CHECK(world.scaleY == doctest::Approx(2));
  CHECK(world.scaleZ == doctest::Approx(2));
  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a missing Rotation is the identity quaternion") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials3d::Position{1, 2, 3});
  const Entity child = fixture.world.spawn(oly::essentials3d::Position{10, 20, 30}, oly::essentials3d::Parent{parent});

  fixture.step();

  const oly::essentials3d::WorldTransform& world = fixture.world.get<oly::essentials3d::WorldTransform>(child);
  CHECK(world.x == doctest::Approx(11));
  CHECK(world.y == doctest::Approx(22));
  CHECK(world.z == doctest::Approx(33));
  CHECK(world.rotationW == doctest::Approx(1));
  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a child with WorldTransform and no Position is skipped by propagation") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials3d::Position{1, 2, 3});
  const Entity child = fixture.world.spawn(oly::essentials3d::WorldTransform{}, oly::essentials3d::Parent{parent});

  fixture.step();

  CHECK(fixture.world.isAlive(child));
  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("the propagation phase runs after Update and before UpdateAfter") {
  Fixture fixture;
  fixture.engine.setTimingEnabled(true);

  fixture.start();

  CHECK(phaseNames(fixture.engine.flushTimings()) == std::vector<std::string>{"oly::app::RebuildDerived", "oly::app::UpdateBefore", "oly::app::Update", "oly::essentials3d::Propagation", "oly::app::UpdateAfter", "oly::app::Render"});
  CHECK_INVARIANTS(fixture.world);
}
