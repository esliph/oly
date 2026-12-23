#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/physics2d/plugin.hpp"
#include "oly/physics2d/schema.generated.hpp"
#include "oly/shapes2d/schema.generated.hpp"

inline constexpr oly::physics2d::Collider AcceptAll{UINT32_MAX, UINT32_MAX};

inline std::vector<oly::ecs::Entity> sortedByKey(std::vector<oly::ecs::Entity> entities) {
  std::sort(entities.begin(), entities.end(), [](oly::ecs::Entity first, oly::ecs::Entity second) static {
    return first.index != second.index ? first.index < second.index : first.generation < second.generation;
  });

  return entities;
}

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

  // beforeFirstFrame runs after the plugins are installed and before the first frame, where systems can still be added.
  explicit CollisionFixture(uint32_t threadCount = 1, const std::function<void(oly::app::Engine&)>& beforeFirstFrame = nullptr)
    : engine(world, makeConfig(threadCount)) {
    engine.declareEvent<oly::physics2d::ContactBegan>();
    engine.declareEvent<oly::physics2d::ContactEnded>();

    engine.on<oly::physics2d::ContactBegan>("test.began", collectBegan, this);
    engine.on<oly::physics2d::ContactEnded>("test.ended", collectEnded, this);

    engine.installPlugin<oly::essentials2d::Plugin>();
    engine.installPlugin<oly::physics2d::Plugin>();

    if (beforeFirstFrame) {
      beforeFirstFrame(engine);
    }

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

  void addBody(oly::ecs::Entity entity, float velocityX, float velocityY) {
    world.add(entity, oly::physics2d::Body{velocityX, velocityY});
  }

  oly::essentials2d::Position position(oly::ecs::Entity entity) {
    return world.get<const oly::essentials2d::Position>(entity);
  }

  oly::physics2d::Body velocity(oly::ecs::Entity entity) {
    return world.get<const oly::physics2d::Body>(entity);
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

  const oly::physics2d::ColliderIndex& index() {
    return world.resource<oly::physics2d::ColliderIndex>();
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
