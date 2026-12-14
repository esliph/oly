#pragma once

#include <cstdint>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/physics2d/plugin.hpp"
#include "oly/physics2d/schema.generated.hpp"
#include "oly/shapes2d/schema.generated.hpp"

inline constexpr oly::physics2d::Collider AcceptAll{UINT32_MAX, UINT32_MAX};

struct CollisionFixture {
 private:
  static constexpr double FixedStep = 1.0 / 60;

  uint32_t stepCount_ = 0;

 public:
  oly::ecs::World world;
  oly::app::Engine engine;
  std::vector<oly::physics2d::ContactBegan> began;
  std::vector<oly::physics2d::ContactEnded> ended;
  std::vector<bool> touchingWhenBegan;

  explicit CollisionFixture(uint32_t threadCount = 1)
    : engine(world, makeConfig(threadCount)) {
    engine.declareEvent<oly::physics2d::ContactBegan>();
    engine.declareEvent<oly::physics2d::ContactEnded>();
    engine.on<oly::physics2d::ContactBegan>("test.began", collectBegan, this);
    engine.on<oly::physics2d::ContactEnded>("test.ended", collectEnded, this);
    engine.installPlugin<oly::essentials2d::Plugin>();
    engine.installPlugin<oly::physics2d::Plugin>();
    engine.frame(0.0);
  }

  oly::ecs::Entity spawnCircle(float x, float y, float radius, oly::physics2d::Collider collider = AcceptAll) {
    return world.spawn(oly::essentials2d::Position{x, y}, oly::essentials2d::Rotation{0.0f}, oly::shapes2d::CircleShape{oly::shapes2d::Circle{radius}}, collider);
  }

  oly::ecs::Entity spawnBox(float x, float y, float halfWidth, float halfHeight, float angle = 0.0f, oly::physics2d::Collider collider = AcceptAll) {
    return world.spawn(oly::essentials2d::Position{x, y}, oly::essentials2d::Rotation{angle}, oly::shapes2d::BoxShape{oly::shapes2d::Box{halfWidth, halfHeight}}, collider);
  }

  oly::ecs::Entity spawnCapsule(float x, float y, float halfLength, float radius, float angle = 0.0f, oly::physics2d::Collider collider = AcceptAll) {
    return world.spawn(oly::essentials2d::Position{x, y}, oly::essentials2d::Rotation{angle}, oly::shapes2d::CapsuleShape{oly::shapes2d::Capsule{halfLength, radius}}, collider);
  }

  void step(uint32_t count = 1) {
    for (uint32_t index = 0; index < count; ++index) {
      ++stepCount_;
      engine.frame(stepCount_ * FixedStep);
    }
  }

  const oly::physics2d::Contacts& contacts() {
    return world.resource<oly::physics2d::Contacts>();
  }

 private:
  static oly::app::EngineConfig makeConfig(uint32_t threadCount) {
    oly::app::EngineConfig config;

    config.threadCount = threadCount;

    return config;
  }

  static void collectBegan(oly::app::HandlerContext& context) {
    CollisionFixture& fixture = *static_cast<CollisionFixture*>(context.userData());

    for (const oly::physics2d::ContactBegan& event : context.events<oly::physics2d::ContactBegan>()) {
      fixture.began.push_back(event);
      fixture.touchingWhenBegan.push_back(fixture.contacts().touching(event.first, event.second));
    }
  }

  static void collectEnded(oly::app::HandlerContext& context) {
    CollisionFixture& fixture = *static_cast<CollisionFixture*>(context.userData());

    for (const oly::physics2d::ContactEnded& event : context.events<oly::physics2d::ContactEnded>()) {
      fixture.ended.push_back(event);
    }
  }
};
