#include <doctest/doctest.h>

#include "collision_fixture.hpp"
#include "components.hpp"
#include "oly/ecs/diagnostics.hpp"

TEST_CASE("the plugin inserts the default settings and an empty Contacts") {
  CollisionFixture fixture;

  fixture.step();

  CHECK(fixture.world.resource<oly::physics2d::ColliderSettings>().cellSize == oly::physics2d::DefaultCellSize);
  CHECK(fixture.contacts().pairs().empty());
  CHECK_INVARIANTS(fixture.world);
}
