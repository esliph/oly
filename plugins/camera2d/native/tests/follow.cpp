#include <doctest/doctest.h>

#include <cstring>
#include <vector>

#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/camera2d/plugin.hpp"
#include "oly/camera2d/schema.generated.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/input/physical_button.hpp"

using oly::camera2d::Camera;
using oly::camera2d::CameraBounds;
using oly::camera2d::CameraFollow;
using oly::camera2d::CameraTarget;
using oly::camera2d::requestCut;
using oly::camera2d::SimulationSettings;
using oly::camera2d::Viewport;
using oly::essentials2d::Parent;
using oly::essentials2d::Position;
using oly::input::Key;

namespace {

  constexpr double FixedStep = 1.0 / 60;

  void installCamera(oly::app::Engine& engine) {
    engine.installPlugin<oly::essentials2d::Plugin>();
    engine.installPlugin<oly::camera2d::Plugin>();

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

    Fixture() {
      installCamera(engine);
      engine.frame(0.0);
    }

    Camera& camera() {
      return world.resource<Camera>();
    }

    CameraFollow& follow() {
      return world.resource<CameraFollow>();
    }

    oly::ecs::Entity spawnTarget(float x, float y) {
      return world.spawn(Position{x, y}, CameraTarget{});
    }

    void step(uint32_t count) {
      for (uint32_t index = 0; index < count; ++index) {
        engine.frame(++steps * FixedStep);
      }
    }
  };

  struct Spawn {
    bool pending = true;
  };

  void spawnAndCut(oly::app::Res<Spawn> spawn, oly::app::Res<CameraFollow> follow, oly::app::Commands commands) {
    if (!spawn->pending) {
      return;
    }

    commands.spawn(Position{300.0f, 200.0f}, CameraTarget{});
    requestCut(*follow);
    spawn->pending = false;
  }

}

TEST_CASE("the camera reaches the target") {
  Fixture fixture;
  fixture.spawnTarget(300.0f, 200.0f);

  fixture.step(600);

  CHECK(fixture.camera().x == doctest::Approx(300.0f).epsilon(0.001));
  CHECK(fixture.camera().y == doctest::Approx(200.0f).epsilon(0.001));
  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a frequency of 0 holds the camera on the target") {
  Fixture fixture;
  fixture.world.resource<SimulationSettings>().followFrequency = 0.0f;
  fixture.spawnTarget(300.0f, 200.0f);

  fixture.step(1);

  CHECK(fixture.camera().x == 300.0f);
  CHECK(fixture.camera().y == 200.0f);
}

TEST_CASE("a target that is a child is followed in the world") {
  Fixture fixture;
  fixture.world.resource<SimulationSettings>().followFrequency = 0.0f;

  const oly::ecs::Entity parent = fixture.world.spawn(Position{100.0f, 0.0f});
  fixture.world.spawn(Position{10.0f, 0.0f}, Parent{parent}, CameraTarget{});

  fixture.step(1);

  CHECK(fixture.camera().x == 110.0f);
  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a cut places the camera and clears the velocity") {
  Fixture fixture;
  fixture.spawnTarget(300.0f, 200.0f);
  fixture.step(5);

  requestCut(fixture.follow());
  fixture.step(1);

  CHECK(fixture.camera().x == 300.0f);
  CHECK(fixture.camera().y == 200.0f);
  CHECK(fixture.follow().velocity.x == 0.0f);
  CHECK(fixture.follow().velocity.y == 0.0f);
  CHECK(fixture.follow().cutRequested == 0);
}

TEST_CASE("a cut with no target waits for one") {
  Fixture fixture;
  requestCut(fixture.follow());
  fixture.step(5);

  fixture.spawnTarget(300.0f, 200.0f);
  fixture.step(1);

  CHECK(fixture.camera().x == 300.0f);
  CHECK(fixture.camera().y == 200.0f);
}

TEST_CASE("a cut in the step that spawns the target") {
  oly::ecs::World world;
  oly::app::Engine engine(world);
  installCamera(engine);
  world.insertResource(Spawn{});
  engine.addSystem<&spawnAndCut>(oly::app::Update{}, "spawnAndCut");

  engine.frame(0.0);
  engine.frame(FixedStep);

  CHECK(world.resource<Camera>().x == 300.0f);
  CHECK(world.resource<Camera>().y == 200.0f);
}

TEST_CASE("with no target the camera stops") {
  Fixture fixture;
  const oly::ecs::Entity target = fixture.spawnTarget(300.0f, 200.0f);
  fixture.step(5);

  fixture.world.destroy(target);
  const Camera before = fixture.camera();
  fixture.step(10);

  CHECK(before.x > 0.0f);
  CHECK(fixture.camera().x == before.x);
  CHECK(fixture.camera().y == before.y);
  CHECK(fixture.follow().velocity.x == 0.0f);
  CHECK(fixture.follow().velocity.y == 0.0f);
}

TEST_CASE("pan does nothing with a target, zoom does") {
  Fixture fixture;
  fixture.spawnTarget(0.0f, 0.0f);
  fixture.engine.actions().buttonDown(Key::D);
  fixture.engine.actions().buttonDown(Key::E);

  fixture.step(60);

  CHECK(fixture.camera().x == 0.0f);
  CHECK(fixture.camera().zoom > 1.0f);
}

TEST_CASE("the limit holds the followed camera") {
  Fixture fixture;
  fixture.world.resource<Viewport>() = Viewport{640.0f, 360.0f};
  fixture.world.resource<CameraBounds>() = CameraBounds{0.0f, 0.0f, 1000.0f, 1000.0f};
  fixture.camera() = Camera{500.0f, 500.0f, 1.0f};
  fixture.spawnTarget(0.0f, 0.0f);

  fixture.step(600);

  CHECK(fixture.camera().x == 320.0f);
  CHECK(fixture.camera().y == 180.0f);
  CHECK(fixture.follow().velocity.x == 0.0f);
  CHECK(fixture.follow().velocity.y == 0.0f);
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

TEST_CASE("with a target the late camera stays on the extracted position") {
  oly::ecs::World world;
  oly::app::EngineConfig config;
  config.pipelined = true;

  oly::app::Engine engine(world, config);
  installCamera(engine);
  world.spawn(Position{300.0f, 200.0f}, CameraTarget{});

  Recorded& recorded = engine.insertFrameResource(Recorded{});

  engine.addSystem<&recordExtracted>(oly::app::Extract{}, "recordExtracted");
  engine.addSystem<&recordLate>(oly::app::Render{}, "recordLate");

  engine.hostInput().buttonDown(Key::D);

  double now = 0.0;

  for (int frameIndex = 0; frameIndex < 100; ++frameIndex) {
    now += 1.0 / 144;
    engine.frame(now);
  }

  engine.waitForSimulation();

  REQUIRE(recorded.late.size() == 100);
  REQUIRE(recorded.extracted.size() == 100);

  for (size_t frameIndex = 0; frameIndex < recorded.late.size(); ++frameIndex) {
    CHECK(std::memcmp(&recorded.late[frameIndex].x, &recorded.extracted[frameIndex].x, sizeof(float)) == 0);
    CHECK(std::memcmp(&recorded.late[frameIndex].y, &recorded.extracted[frameIndex].y, sizeof(float)) == 0);
  }

  CHECK(recorded.extracted.back().x > 0.0f);
}
#endif
