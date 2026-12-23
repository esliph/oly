#include <doctest/doctest.h>

#include <string_view>

#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/core/stable_id.hpp"
#include "oly/ecs/component.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/ecs/world.hpp"
#include "oly/kinematics/plugin.hpp"
#include "schema.generated.hpp"

TEST_CASE("two plugins' Body types coexist") {
  const oly::ecs::ComponentId kinematicsBody = oly::ecs::componentId<oly::kinematics::Body>();
  const oly::ecs::ComponentId thrusterBody = oly::ecs::componentId<thruster::Body>();

  CHECK(kinematicsBody != thrusterBody);
  CHECK(oly::ecs::typeInfo(kinematicsBody).name == std::string_view("kinematics::Body"));
  CHECK(oly::ecs::typeInfo(thrusterBody).name == std::string_view("thruster::Body"));

  oly::ecs::World world;

  const oly::ecs::Entity entity = world.spawn();

  world.add(entity, oly::kinematics::Body{1.0f});
  world.add(entity, thruster::Body{2.0f});

  const auto invariants = oly::ecs::checkInvariants(world);

  CHECK_MESSAGE(invariants.has_value(), invariants.error_or(""));
}

TEST_CASE("setUpGame installs the plugin with an install and skips the one without") {
  oly::ecs::World world;
  oly::app::Engine engine(world);

  const int before = oly::kinematics::Plugin::installCount();

  oly::app::setUpGame(engine);

  CHECK(oly::kinematics::Plugin::installCount() == before + 1);
  CHECK_NOTHROW(engine.plugin<oly::kinematics::Plugin>());
}

// Its own ctest entry (fixture.namespaces.resolution): alone in the process, only declareSchema can have registered
// thruster::Body, which no install names.
TEST_CASE("setUpGame resolves every schema type before its first use") {
  oly::ecs::World world;
  oly::app::Engine engine(world);

  oly::app::setUpGame(engine);

  CHECK(oly::ecs::findComponentId(oly::core::stableIdOf("thruster::Body")).has_value());

  REQUIRE(!engine.reflection().empty());
  CHECK(engine.reflection().front().qualifiedName == "app::Clock");
}
