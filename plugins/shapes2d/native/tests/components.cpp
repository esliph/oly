#include "components.hpp"

#include <doctest/doctest.h>

#include <cstdint>
#include <numbers>

#include "oly/app/engine.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/shapes2d/geometry.hpp"
#include "oly/shapes2d/schema.generated.hpp"

namespace {

  constexpr double FixedStep = 1.0 / 60;
  constexpr float QuarterTurn = std::numbers::pi_v<float> / 2;

  struct Fixture {
    oly::ecs::World world;
    oly::app::Engine engine{world};

    Fixture() {
      engine.installPlugin<oly::essentials2d::Plugin>();
      engine.frame(0.0);
    }

    void step(uint32_t count) {
      for (uint32_t step = 1; step <= count; ++step) {
        engine.frame(step * FixedStep);
      }
    }
  };

}

TEST_CASE("an entity carries a shape component next to its transform") {
  oly::ecs::World world;

  const oly::ecs::Entity circle = world.spawn(oly::essentials2d::Position{1.0f, 2.0f}, oly::shapes2d::CircleShape{{0.5f}});
  const oly::ecs::Entity box = world.spawn(oly::essentials2d::Position{3.0f, 4.0f}, oly::shapes2d::BoxShape{{2.0f, 1.0f}});
  const oly::ecs::Entity capsule = world.spawn(oly::essentials2d::Position{5.0f, 6.0f}, oly::shapes2d::CapsuleShape{{3.0f, 0.25f}});

  CHECK_INVARIANTS(world);

  CHECK(world.get<oly::shapes2d::CircleShape>(circle).circle.radius == 0.5f);
  CHECK(world.get<oly::shapes2d::BoxShape>(box).box.halfHeight == 1.0f);
  CHECK(world.get<oly::shapes2d::CapsuleShape>(capsule).capsule.halfLength == 3.0f);
}

TEST_CASE("a shape posed from a propagated WorldTransform gives its world bounds") {
  Fixture fixture;

  const oly::ecs::Entity box = fixture.world.spawn(oly::essentials2d::Position{5.0f, -3.0f}, oly::essentials2d::Rotation{0.0f},
                                                   oly::essentials2d::Scale{2.0f, 1.0f}, oly::shapes2d::BoxShape{{1.0f, 2.0f}});
  const oly::ecs::Entity parent = fixture.world.spawn(oly::essentials2d::Position{5.0f, -3.0f}, oly::essentials2d::Rotation{QuarterTurn});
  const oly::ecs::Entity child = fixture.world.spawn(oly::essentials2d::Position{2.0f, 0.0f}, oly::essentials2d::Parent{parent},
                                                     oly::shapes2d::CircleShape{{1.0f}});

  fixture.step(1);

  const oly::shapes2d::Obb posedBox = oly::shapes2d::pose(fixture.world.get<oly::shapes2d::BoxShape>(box).box, fixture.world.get<oly::essentials2d::WorldTransform>(box));
  const oly::shapes2d::Aabb boxBounds = oly::shapes2d::bounds(posedBox);
  const oly::shapes2d::WorldCircle posedCircle = oly::shapes2d::pose(fixture.world.get<oly::shapes2d::CircleShape>(child).circle, fixture.world.get<oly::essentials2d::WorldTransform>(child));
  const oly::shapes2d::Aabb circleBounds = oly::shapes2d::bounds(posedCircle);

  CHECK(boxBounds.minX == doctest::Approx(3.0f));
  CHECK(boxBounds.minY == doctest::Approx(-5.0f));
  CHECK(boxBounds.maxX == doctest::Approx(7.0f));
  CHECK(boxBounds.maxY == doctest::Approx(-1.0f));

  CHECK(circleBounds.minX == doctest::Approx(4.0f));
  CHECK(circleBounds.minY == doctest::Approx(-2.0f));
  CHECK(circleBounds.maxX == doctest::Approx(6.0f));
  CHECK(circleBounds.maxY == doctest::Approx(0.0f));

  CHECK_INVARIANTS(fixture.world);
}
