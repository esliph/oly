#include "oly/camera2d/shake.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <cstring>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/camera2d/plugin.hpp"
#include "oly/input/physical_button.hpp"

using oly::camera2d::Camera;
using oly::camera2d::CameraShake;
using oly::camera2d::FrameSettings;
using oly::camera2d::LateCamera;
using oly::camera2d::shakeOffset;
using oly::input::Key;

namespace {

  constexpr double FixedStep = 1.0 / 60;

  struct Offsets {
    std::vector<oly::math::Vector2> late;
  };

  void recordOffset(oly::app::FrameRes<const LateCamera> late, oly::app::FrameRes<Offsets> offsets) {
    offsets->late.push_back(late->offset);
  }

  struct Fixture {
    oly::ecs::World world;
    oly::app::Engine engine{world};
    double now = 0.0;

    Fixture() {
      engine.installPlugin<oly::camera2d::Plugin>();

      engine.declareAction(oly::camera2d::pan.id);
      engine.declareAction(oly::camera2d::zoomIn.id);
      engine.declareAction(oly::camera2d::zoomOut.id);

      engine.actions().bind(oly::camera2d::pan, {Key::W, Key::S, Key::A, Key::D});
      engine.actions().bind(oly::camera2d::zoomIn, Key::E);
    }

    float& trauma() {
      return world.resource<CameraShake>().trauma;
    }

    void frames(uint32_t count, double interval) {
      for (uint32_t index = 0; index < count; ++index) {
        now += interval;
        engine.frame(now);
      }
    }
  };

}

TEST_CASE("no trauma or a scale of 0 gives an offset of exactly 0") {
  const oly::math::Vector2 still = shakeOffset(0.0f, 1.0f, 0.123, FrameSettings{});
  const oly::math::Vector2 off = shakeOffset(1.0f, 1.0f, 0.123, FrameSettings{.shakeScale = 0.0f});

  CHECK(still.x == 0.0f);
  CHECK(still.y == 0.0f);
  CHECK(off.x == 0.0f);
  CHECK(off.y == 0.0f);
}

TEST_CASE("the offset stays within the distance") {
  float largest = 0.0f;

  for (int index = 0; index < 1000; ++index) {
    const oly::math::Vector2 offset = shakeOffset(50.0f, 2.0f, index * 0.007, FrameSettings{});

    CHECK(std::abs(offset.x) <= 6.0f);
    CHECK(std::abs(offset.y) <= 6.0f);
    largest = std::fmax(largest, std::fmax(std::abs(offset.x), std::abs(offset.y)));
  }

  CHECK(largest > 1.0f);
}

TEST_CASE("the offset is continuous") {
  oly::math::Vector2 previous = shakeOffset(1.0f, 1.0f, 0.0, FrameSettings{});

  for (int index = 1; index <= 2000; ++index) {
    const oly::math::Vector2 offset = shakeOffset(1.0f, 1.0f, index * 0.001, FrameSettings{});

    CHECK(std::abs(offset.x - previous.x) <= 1.0f);
    CHECK(std::abs(offset.y - previous.y) <= 1.0f);
    previous = offset;
  }
}

TEST_CASE("trauma decays by 1 per second") {
  Fixture fixture;
  fixture.engine.frame(0.0);

  fixture.trauma() = 1.0f;
  fixture.frames(30, FixedStep);
  const float half = fixture.trauma();

  fixture.frames(90, FixedStep);
  const float none = fixture.trauma();

  fixture.trauma() = 50.0f;
  fixture.frames(1, FixedStep);

  CHECK(half == doctest::Approx(0.5f));
  CHECK(none == 0.0f);
  CHECK(fixture.trauma() <= 1.0f);
}

TEST_CASE("Camera is the same with and without trauma") {
  Camera cameras[2];

  for (int run = 0; run < 2; ++run) {
    Fixture fixture;
    fixture.engine.actions().buttonDown(Key::D);
    fixture.engine.actions().buttonDown(Key::E);
    fixture.engine.frame(0.0);

    if (run == 1) {
      fixture.trauma() = 1.0f;
    }

    fixture.frames(100, FixedStep);
    cameras[run] = fixture.world.resource<Camera>();
  }

  CHECK(std::memcmp(&cameras[0], &cameras[1], sizeof(Camera)) == 0);
}

TEST_CASE("a pause freezes the offset") {
  Fixture fixture;
  Offsets& offsets = fixture.engine.insertFrameResource(Offsets{});
  fixture.engine.addSystem<&recordOffset>(oly::app::Render{}, "recordOffset");

  fixture.engine.frame(0.0);
  fixture.trauma() = 1.0f;
  fixture.frames(5, FixedStep);
  fixture.engine.pause();
  fixture.frames(1, FixedStep);

  const size_t firstPaused = offsets.late.size();
  fixture.frames(20, 0.005);

  const oly::math::Vector2 frozen = offsets.late[firstPaused - 1];

  CHECK((frozen.x != 0.0f || frozen.y != 0.0f));

  for (size_t frameIndex = firstPaused; frameIndex < offsets.late.size(); ++frameIndex) {
    CHECK(std::memcmp(&offsets.late[frameIndex], &frozen, sizeof(frozen)) == 0);
  }
}
