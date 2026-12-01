#include <doctest/doctest.h>

#include <cmath>

#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/camera2d/plugin.hpp"
#include "oly/camera2d/schema.generated.hpp"
#include "oly/core/identity.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/ecs/world.hpp"
#include "oly/input/physical_button.hpp"

using oly::input::Key;

namespace {
  constexpr double FixedStep = 1.0 / 60;
  constexpr uint32_t StepsPerSecond = 60;

  struct Fixture {
    oly::ecs::World world;
    oly::app::Engine engine{world};
    uint32_t steps = 0;

    Fixture() {
      engine.installPlugin<oly::camera2d::Plugin>();
      engine.declareAction(oly::camera2d::pan.id);
      engine.declareAction(oly::camera2d::zoomIn.id);
      engine.declareAction(oly::camera2d::zoomOut.id);

      engine.actions().bind(oly::camera2d::pan, {Key::W, Key::S, Key::A, Key::D});
      engine.actions().bind(oly::camera2d::zoomIn, Key::E);
      engine.actions().bind(oly::camera2d::zoomOut, Key::Q);
      engine.frame(0.0);
    }

    oly::camera2d::Camera& camera() {
      return world.resource<oly::camera2d::Camera>();
    }

    void step(uint32_t count) {
      for (uint32_t index = 0; index < count; ++index) {
        engine.frame(++steps * FixedStep);
      }
    }
  };
}

TEST_CASE("pan moves the camera by PanSpeed / zoom per second") {
  Fixture fixture;
  fixture.camera().zoom = 2.0f;
  fixture.engine.actions().buttonDown(Key::D);

  fixture.step(StepsPerSecond);

  CHECK(fixture.camera().x == doctest::Approx(200.0f).epsilon(0.001));
  CHECK(fixture.camera().y == doctest::Approx(0.0f));
  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("zoomIn and zoomOut stay within the clamp") {
  Fixture fixture;
  fixture.engine.actions().buttonDown(Key::E);

  fixture.step(StepsPerSecond * 10);
  const float zoomedIn = fixture.camera().zoom;
  fixture.engine.actions().buttonUp(Key::E);
  fixture.engine.actions().buttonDown(Key::Q);
  fixture.step(StepsPerSecond * 10);

  CHECK(zoomedIn == doctest::Approx(8.0f));
  CHECK(fixture.camera().zoom == doctest::Approx(0.05f));
  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("two Engines on one World share one Camera") {
  oly::ecs::World world;
  oly::app::Engine first(world);
  first.installPlugin<oly::camera2d::Plugin>();
  world.resource<oly::camera2d::Camera>().x = 5.0f;
  oly::app::Engine second(world);

  second.installPlugin<oly::camera2d::Plugin>();

  CHECK(world.resource<oly::camera2d::Camera>().x == 5.0f);
  CHECK_INVARIANTS(world);
}

TEST_CASE("the camera is a schema resource with a stable id, inserted at zoom 1") {
  static_assert(oly::core::HasIdentity<oly::camera2d::Camera>);

  Fixture fixture;

  CHECK(oly::core::Identity<oly::camera2d::Camera>::qualifiedName == "camera2d::Camera");
  CHECK(fixture.camera().zoom == 1.0f);
  CHECK_INVARIANTS(fixture.world);
}
