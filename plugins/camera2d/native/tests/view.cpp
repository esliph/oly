#include "oly/camera2d/view.hpp"

#include <doctest/doctest.h>

#include <cstddef>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/camera2d/plugin.hpp"
#include "oly/core/identity.hpp"
#include "oly/core/reflection.hpp"

using oly::camera2d::Camera;
using oly::camera2d::screenToWorld;
using oly::camera2d::Viewport;
using oly::camera2d::worldToScreen;

namespace {

  using oly::core::DescriptorKind;
  using oly::core::FieldDescriptor;
  using oly::core::FieldType;
  using oly::core::TypeDescriptor;

  constexpr Camera SomeCamera{100.0f, 50.0f, 2.0f};
  constexpr Viewport SomeViewport{640.0f, 360.0f};

  // The part of the reflection table that a save of this plugin needs, written by hand because a plugin test cannot be a game.
  constexpr FieldDescriptor clockFields[] = {
    {"steps", FieldType::U64, 0, 0, oly::core::NoStableId},
    {"accumulator", FieldType::F64, 8, 0, oly::core::NoStableId},
    {"paused", FieldType::U8, 16, 0, oly::core::NoStableId},
  };
  constexpr FieldDescriptor cameraFields[] = {
    {"x", FieldType::F32, 0, 0, oly::core::NoStableId},
    {"y", FieldType::F32, 4, 0, oly::core::NoStableId},
    {"zoom", FieldType::F32, 8, 0, oly::core::NoStableId},
  };

  constexpr FieldDescriptor boundsFields[] = {
    {"minX", FieldType::F32, 0, 0, oly::core::NoStableId},
    {"minY", FieldType::F32, 4, 0, oly::core::NoStableId},
    {"maxX", FieldType::F32, 8, 0, oly::core::NoStableId},
    {"maxY", FieldType::F32, 12, 0, oly::core::NoStableId},
  };

  constexpr FieldDescriptor vectorFields[] = {
    {"x", FieldType::F32, 0, 0, oly::core::NoStableId},
    {"y", FieldType::F32, 4, 0, oly::core::NoStableId},
  };
  constexpr FieldDescriptor followFields[] = {
    {"velocity", FieldType::Struct, 0, 0, oly::core::stableIdOf("math::Vector2")},
    {"cutRequested", FieldType::U32, 8, 0, oly::core::NoStableId},
  };

  constexpr FieldDescriptor shakeFields[] = {{"trauma", FieldType::F32, 0, 0, oly::core::NoStableId}};

  constexpr TypeDescriptor table[] = {
    {"app::Clock", oly::core::stableIdOf("app::Clock"), DescriptorKind::Struct, 24, 8, true, clockFields, {}},
    {"camera2d::Camera", oly::core::stableIdOf("camera2d::Camera"), DescriptorKind::Resource, 12, 4, false, cameraFields, {}},
    {"camera2d::CameraBounds", oly::core::stableIdOf("camera2d::CameraBounds"), DescriptorKind::Resource, 16, 4, false, boundsFields, {}},
    {"math::Vector2", oly::core::stableIdOf("math::Vector2"), DescriptorKind::Struct, 8, 4, false, vectorFields, {}},
    {"camera2d::CameraFollow", oly::core::stableIdOf("camera2d::CameraFollow"), DescriptorKind::Resource, 12, 4, false, followFields, {}},
    {"camera2d::CameraShake", oly::core::stableIdOf("camera2d::CameraShake"), DescriptorKind::Resource, 4, 4, false, shakeFields, {}},
  };

  struct Rig {
    oly::ecs::World world;
    oly::app::Engine engine{world};

    Rig() {
      engine.declareReflection(table);
      engine.installPlugin<oly::camera2d::Plugin>();
    }
  };

}

TEST_CASE("the centre of the screen is the centre of the camera") {
  const oly::math::Vector2 world = screenToWorld(SomeCamera, SomeViewport, {320.0f, 180.0f});

  CHECK(world.x == 100.0f);
  CHECK(world.y == 50.0f);
}

TEST_CASE("a corner of the screen is a corner of the visible area") {
  const oly::math::Vector2 corner = screenToWorld(SomeCamera, SomeViewport, {0.0f, 0.0f});
  const oly::shapes2d::Aabb area = oly::camera2d::visibleArea(SomeCamera, SomeViewport);

  CHECK(corner.x == -60.0f);
  CHECK(corner.y == -40.0f);
  CHECK(area.minX == -60.0f);
  CHECK(area.minY == -40.0f);
  CHECK(area.maxX == 260.0f);
  CHECK(area.maxY == 140.0f);
}

TEST_CASE("worldToScreen undoes screenToWorld") {
  const oly::math::Vector2 points[] = {{0.0f, 0.0f}, {13.0f, 359.0f}, {640.0f, 360.0f}};

  for (const oly::math::Vector2& point : points) {
    const oly::math::Vector2 world = screenToWorld(SomeCamera, SomeViewport, point);
    const oly::math::Vector2 screen = worldToScreen(SomeCamera, SomeViewport, world);

    CHECK(screen.x == doctest::Approx(point.x).epsilon(0.001));
    CHECK(screen.y == doctest::Approx(point.y).epsilon(0.001));
  }
}

TEST_CASE("a load keeps the current Viewport") {
  Rig original;
  original.world.resource<Viewport>() = SomeViewport;

  const std::vector<std::byte> save = original.engine.save();
  Rig restored;
  restored.world.resource<Viewport>() = Viewport{1280.0f, 720.0f};

  const oly::app::LoadReport report = restored.engine.restore(save);

  REQUIRE(report.refusal.empty());
  CHECK(restored.world.resource<Viewport>().width == 1280.0f);
  CHECK(restored.world.resource<Viewport>().height == 720.0f);
}
