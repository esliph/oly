#include <doctest/doctest.h>

#include <string>

#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/bells/plugin.hpp"
#include "oly/bells/schema.generated.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/input/physical_button.hpp"
#include "oly/lights/plugin.hpp"
#include "oly/lights/schema.generated.hpp"

using oly::app::Engine;
using oly::app::NoStateIndex;
using oly::app::State;
using oly::input::Key;

namespace {

  void expectValidWorld(const oly::ecs::World& world) {
    const auto invariants = oly::ecs::checkInvariants(world);

    CHECK_MESSAGE(invariants.has_value(), invariants.error_or(""));
  }

  struct Fixture {
    oly::ecs::World world;
    Engine engine{world};
    double now = 0.0;

    Fixture() {
      oly::app::setUpGame(engine);
      engine.actions().bind(oly::lights::toggle, Key::Space);
      engine.actions().bind(oly::bells::ring, Key::Q);
    }

    void start() {
      engine.frame(0.0);
      step();
    }

    void step() {
      now += 1.0 / 60;
      engine.frame(now);
    }

    void press(oly::input::PhysicalButton button) {
      engine.actions().buttonDown(button);
      step();
      engine.actions().buttonUp(button);
      step();
    }
  };

}

TEST_CASE("each plugin's action and machine work") {
  Fixture fixture;

  fixture.start();

  fixture.engine.actions().buttonDown(Key::Space);
  fixture.engine.actions().buttonDown(Key::Q);

  fixture.step();
  fixture.step();

  CHECK(fixture.engine.state(oly::lights::light) == oly::lights::on);
  CHECK(fixture.engine.state(oly::bells::bell) == oly::bells::ringing);

  CHECK(fixture.world.tryResource<oly::lights::PressCount>()->value == 1);
  CHECK(fixture.world.tryResource<oly::bells::PressCount>()->value == 1);

  expectValidWorld(fixture.world);
}

TEST_CASE("a plugin's machine binds under another plugin's state") {
  Fixture fixture;

  fixture.engine.bindSubMachine(oly::bells::bell, oly::lights::on);

  fixture.start();

  const State bellInactive{oly::bells::bell.id, NoStateIndex};

  const State beforeLightOn = fixture.engine.state(oly::bells::bell);

  fixture.press(Key::Space);

  const State whileLightOn = fixture.engine.state(oly::bells::bell);

  fixture.press(Key::Space);

  const State afterLightOff = fixture.engine.state(oly::bells::bell);

  CHECK(beforeLightOn == bellInactive);
  CHECK(whileLightOn == oly::bells::silent);
  CHECK(afterLightOff == bellInactive);

  expectValidWorld(fixture.world);
}

TEST_CASE("the install order is the list's") {
  Fixture fixture;

  fixture.start();

  const auto lightsSystem = fixture.engine.plugin<oly::lights::Plugin>().system();
  const auto bellsSystem = fixture.engine.plugin<oly::bells::Plugin>().system();

#ifdef ORDER_LIGHTS_FIRST
  CHECK(lightsSystem < bellsSystem);
#else
  CHECK(bellsSystem < lightsSystem);
#endif
  expectValidWorld(fixture.world);
}
