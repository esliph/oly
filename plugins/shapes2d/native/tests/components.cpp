#include "components.hpp"

#include <doctest/doctest.h>

#include "oly/ecs/world.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/shapes2d/schema.generated.hpp"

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
