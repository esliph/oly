#include <doctest/doctest.h>

#include <cstring>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/camera2d/plugin.hpp"
#include "oly/input/physical_button.hpp"

using oly::camera2d::Camera;
using oly::camera2d::Config;
using oly::camera2d::SimulationSettings;
using oly::input::Key;

namespace {

  constexpr double FixedStep = 1.0 / 60;

  void declareAndBind(oly::app::Engine& engine) {
    engine.declareAction(oly::camera2d::pan.id);
    engine.declareAction(oly::camera2d::zoomIn.id);
    engine.declareAction(oly::camera2d::zoomOut.id);

    engine.actions().bind(oly::camera2d::pan, {Key::W, Key::S, Key::A, Key::D});
    engine.actions().bind(oly::camera2d::zoomIn, Key::E);
    engine.actions().bind(oly::camera2d::zoomOut, Key::Q);
  }

  struct Fixture {
    oly::ecs::World world;
    oly::app::Engine engine{world};
    uint32_t steps = 0;

    explicit Fixture(const Config& config = {}) {
      engine.installPlugin<oly::camera2d::Plugin>(config);
      declareAndBind(engine);
      engine.frame(0.0);
    }

    Camera& camera() {
      return world.resource<Camera>();
    }

    void step(uint32_t count) {
      for (uint32_t index = 0; index < count; ++index) {
        engine.frame(++steps * FixedStep);
      }
    }
  };

}

TEST_CASE("Config sets the pan speed") {
  Fixture fixture(Config{.simulation = {.panSpeed = 100.0f}});
  fixture.engine.actions().buttonDown(Key::D);

  fixture.step(60);

  CHECK(fixture.camera().x == doctest::Approx(100.0f).epsilon(0.001));
}

TEST_CASE("a change of the settings applies from the next step") {
  Fixture fixture;
  fixture.engine.actions().buttonDown(Key::D);

  fixture.step(60);
  fixture.world.resource<SimulationSettings>().panSpeed = 0.0f;
  fixture.step(60);

  CHECK(fixture.camera().x == doctest::Approx(400.0f).epsilon(0.001));
}

TEST_CASE("the zoom range comes from the settings") {
  Fixture fixture(Config{.simulation = {.minimumZoom = 0.5f, .maximumZoom = 2.0f}});
  fixture.engine.actions().buttonDown(Key::E);

  fixture.step(600);
  const float zoomedIn = fixture.camera().zoom;

  fixture.engine.actions().buttonUp(Key::E);
  fixture.engine.actions().buttonDown(Key::Q);
  fixture.step(600);

  CHECK(zoomedIn == 2.0f);
  CHECK(fixture.camera().zoom == 0.5f);
}

// A web build has no threads, so it cannot run the pipelined mode.
#if !defined(__EMSCRIPTEN__)
namespace {

  struct Recorded {
    std::vector<Camera> late;
    std::vector<Camera> extracted;
  };

  void recordExtracted(oly::app::Res<const Camera> camera, oly::app::FrameRes<Recorded> recorded) {
    recorded->extracted.push_back(*camera);
  }

  void recordLate(oly::app::FrameRes<const oly::camera2d::LateCamera> late, oly::app::FrameRes<Recorded> recorded) {
    recorded->late.push_back(late->camera);
  }

}

TEST_CASE("the late camera uses the settings of the World") {
  oly::ecs::World world;
  oly::app::EngineConfig config;
  config.pipelined = true;

  oly::app::Engine engine(world, config);

  engine.installPlugin<oly::camera2d::Plugin>();
  declareAndBind(engine);
  world.resource<SimulationSettings>().panSpeed = 100.0f;

  Recorded& recorded = engine.insertFrameResource(Recorded{});

  engine.addSystem<&recordExtracted>(oly::app::Extract{}, "recordExtracted");
  engine.addSystem<&recordLate>(oly::app::Render{}, "recordLate");

  engine.hostInput().buttonDown(Key::D);

  double now = 0.0;

  for (int frameIndex = 0; frameIndex < 30; ++frameIndex) {
    now += 2.5 * FixedStep;
    engine.frame(now);
  }

  engine.waitForSimulation();

  REQUIRE(recorded.late.size() == 30);
  REQUIRE(recorded.extracted.size() == 30);

  for (size_t frameIndex = 0; frameIndex + 1 < recorded.late.size(); ++frameIndex) {
    CHECK(std::memcmp(&recorded.late[frameIndex], &recorded.extracted[frameIndex + 1], sizeof(Camera)) == 0);
  }

  CHECK(recorded.extracted.back().x > 0.0f);
  CHECK(recorded.extracted.back().x < 200.0f);
}
#endif
