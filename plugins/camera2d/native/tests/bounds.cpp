#include "oly/camera2d/bounds.hpp"

#include <doctest/doctest.h>

#include <cstring>
#include <limits>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/camera2d/plugin.hpp"
#include "oly/input/physical_button.hpp"
#include "oly/math/random.hpp"

using oly::camera2d::Camera;
using oly::camera2d::CameraBounds;
using oly::camera2d::insideBounds;
using oly::camera2d::Unbounded;
using oly::camera2d::Viewport;

namespace {

  constexpr Viewport SomeViewport{640.0f, 360.0f};
  constexpr CameraBounds Map{0.0f, 0.0f, 1000.0f, 1000.0f};

  void pushLeft(oly::app::Res<Camera> camera) {
    camera->x = -100.0f;
  }

}

TEST_CASE("the visible area stays inside") {
  const Camera low = insideBounds(Camera{0.0f, 0.0f, 1.0f}, Map, SomeViewport);
  const Camera high = insideBounds(Camera{2000.0f, 2000.0f, 1.0f}, Map, SomeViewport);

  CHECK(low.x == 320.0f);
  CHECK(low.y == 180.0f);
  CHECK(low.zoom == 1.0f);
  CHECK(high.x == 680.0f);
  CHECK(high.y == 820.0f);
}

TEST_CASE("a map smaller than the view is centred") {
  const Camera camera = insideBounds(Camera{0.0f, 2000.0f, 0.5f}, Map, SomeViewport);

  CHECK(camera.x == 500.0f);
  CHECK(camera.y == 640.0f);
}

TEST_CASE("applying the limit twice gives the same bits") {
  oly::math::Random random{7};

  for (int index = 0; index < 200; ++index) {
    const float x = oly::math::between(random, -2000.0f, 3000.0f);
    const float y = oly::math::between(random, -2000.0f, 3000.0f);
    const float zoom = oly::math::between(random, 0.05f, 8.0f);

    const Camera once = insideBounds(Camera{x, y, zoom}, Map, SomeViewport);
    const Camera twice = insideBounds(once, Map, SomeViewport);

    CHECK(std::memcmp(&once, &twice, sizeof(Camera)) == 0);
  }
}

TEST_CASE("with no limit the camera keeps its bits, and needs no Viewport") {
  const Camera camera{-0.0f, 1.0e30f, 2.0f};

  const Camera limited = insideBounds(camera, Unbounded, Viewport{});

  CHECK(std::memcmp(&camera, &limited, sizeof(Camera)) == 0);
}

TEST_CASE("one open side") {
  constexpr float Open = std::numeric_limits<float>::infinity();
  constexpr CameraBounds Corner{0.0f, 0.0f, Open, Open};

  const Camera low = insideBounds(Camera{-500.0f, -500.0f, 1.0f}, Corner, SomeViewport);
  const Camera far = insideBounds(Camera{5000.0f, 5000.0f, 1.0f}, Corner, SomeViewport);

  CHECK(low.x == 320.0f);
  CHECK(low.y == 180.0f);
  CHECK(far.x == 5000.0f);
  CHECK(far.y == 5000.0f);
}

TEST_CASE("a camera the game writes in UpdateAfter is limited in the same step") {
  oly::ecs::World world;
  oly::app::Engine engine(world);

  engine.installPlugin<oly::camera2d::Plugin>();
  engine.declareAction(oly::camera2d::pan.id);
  engine.declareAction(oly::camera2d::zoomIn.id);
  engine.declareAction(oly::camera2d::zoomOut.id);

  world.resource<Viewport>() = SomeViewport;
  world.resource<CameraBounds>() = Map;

  engine.addSystem<&pushLeft>(oly::app::UpdateAfter{}, "pushLeft");

  engine.frame(0.0);
  engine.frame(1.0 / 60);

  CHECK(world.resource<Camera>().x == 320.0f);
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

TEST_CASE("the late camera equals the next extraction with a limit active, bit for bit") {
  for (const double refreshRate : {60.0, 144.0}) {
    CAPTURE(refreshRate);

    oly::ecs::World world;
    oly::app::EngineConfig config;
    config.pipelined = true;

    oly::app::Engine engine(world, config);

    engine.installPlugin<oly::camera2d::Plugin>();
    engine.declareAction(oly::camera2d::pan.id);
    engine.declareAction(oly::camera2d::zoomIn.id);
    engine.declareAction(oly::camera2d::zoomOut.id);
    engine.actions().bind(oly::camera2d::pan, {oly::input::Key::W, oly::input::Key::S, oly::input::Key::A, oly::input::Key::D});
    engine.actions().bind(oly::camera2d::zoomOut, oly::input::Key::Q);

    world.resource<Viewport>() = SomeViewport;
    world.resource<CameraBounds>() = Map;
    world.resource<Camera>() = Camera{500.0f, 500.0f, 1.0f};

    Recorded& recorded = engine.insertFrameResource(Recorded{});

    engine.addSystem<&recordExtracted>(oly::app::Extract{}, "recordExtracted");
    engine.addSystem<&recordLate>(oly::app::Render{}, "recordLate");

    engine.hostInput().buttonDown(oly::input::Key::D);
    engine.hostInput().buttonDown(oly::input::Key::Q);

    double now = 0.0;

    for (int frameIndex = 0; frameIndex < 100; ++frameIndex) {
      now += 1.0 / refreshRate;
      engine.frame(now);
    }

    engine.waitForSimulation();

    REQUIRE(recorded.late.size() == 100);
    REQUIRE(recorded.extracted.size() == 100);

    for (size_t frameIndex = 0; frameIndex + 1 < recorded.late.size(); ++frameIndex) {
      CHECK(std::memcmp(&recorded.late[frameIndex], &recorded.extracted[frameIndex + 1], sizeof(Camera)) == 0);
    }

    // The view outgrew the map while D was held: only the limit keeps x at the centre.
    CHECK(recorded.extracted.back().x == 500.0f);
  }
}
#endif
