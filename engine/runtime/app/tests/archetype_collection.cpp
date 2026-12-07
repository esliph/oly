#include <doctest/doctest.h>

#include <cstdint>

#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/handler.hpp"
#include "oly/ecs/diagnostics.hpp"

using oly::app::Commands;
using oly::app::Engine;
using oly::app::EngineConfig;
using oly::app::Events;
using oly::app::HandlerContext;
using oly::app::Query;
using oly::app::Res;
using oly::app::Update;
using oly::ecs::With;

namespace {
  struct Doomed {};

  struct Poke {};

  struct Steps {
    uint32_t count = 0;
  };

  void destroyDoomed(Query<const A, With<Doomed>> doomed, Commands commands) {
    doomed.each([&](oly::ecs::Entity entity, const A&) { commands.destroy(entity); });
  }

  void countStep(Res<Steps> steps) {
    ++steps->count;
  }

  void emitPoke(Events<Poke> pokes) {
    pokes.emit(Poke{});
  }

  void destroyDoomedEntity(HandlerContext& context) {
    const oly::ecs::Entity entity = *static_cast<oly::ecs::Entity*>(context.userData());

    if (context.isAlive(entity)) {
      context.destroy(entity);
    }
  }

  struct Fixture {
    oly::ecs::World world;
    Engine engine;
    Steps& steps = world.insertResource(Steps());
    oly::ecs::Entity doomed;
    double now = 0.0;

    explicit Fixture(uint32_t idleCollections = 3)
      : engine(world, EngineConfig{.fixedHz = 60.0, .archetypeIdleCollections = idleCollections}) {
      engine.addSystem<&countStep>(Update{}, "countStep");
      doomed = world.spawn(A{1}, Doomed{});
    }

    // Registration closes at the first frame, so each test registers its systems before it.
    void start() {
      engine.frame(0.0);
    }

    // One frame of exactly one fixed step.
    void step() {
      const uint32_t before = steps.count;
      now += 1.0 / 60;
      engine.frame(now);
      REQUIRE(steps.count == before + 1);
    }
  };
}

TEST_CASE("the engine removes an archetype after K fixed steps") {
  Fixture fixture;
  fixture.engine.addSystem<&destroyDoomed>(Update{}, "destroyDoomed");
  fixture.start();

  fixture.step();
  fixture.step();
  CHECK(oly::ecs::archetypeRemovalCount(fixture.world) == 0);

  fixture.step();
  CHECK(oly::ecs::archetypeRemovalCount(fixture.world) == 1);
  CHECK(oly::ecs::archetypeCount(fixture.world) == 1);
  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("paused steps collect too") {
  Fixture fixture;
  fixture.engine.addSystem<&destroyDoomed>(Update{}, "destroyDoomed");
  fixture.start();

  fixture.step();
  fixture.engine.pause();
  fixture.now += 1.0 / 60;
  fixture.engine.frame(fixture.now);
  fixture.now += 1.0 / 60;
  fixture.engine.frame(fixture.now);

  CHECK(oly::ecs::archetypeRemovalCount(fixture.world) == 1);
  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("an event handler that empties a table counts from that step") {
  Fixture fixture;
  fixture.engine.declareEvent<Poke>();
  fixture.engine.addSystem<&emitPoke>(Update{}, "emitPoke");
  fixture.engine.on<Poke>("destroyDoomed", destroyDoomedEntity, &fixture.doomed);
  fixture.start();

  fixture.step();
  fixture.step();
  CHECK(oly::ecs::archetypeRemovalCount(fixture.world) == 0);

  fixture.step();
  CHECK(oly::ecs::archetypeRemovalCount(fixture.world) == 1);
  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("0 never removes") {
  Fixture fixture(0);
  fixture.engine.addSystem<&destroyDoomed>(Update{}, "destroyDoomed");
  fixture.start();

  for (uint32_t index = 0; index < 100; ++index) {
    fixture.step();
  }

  CHECK(oly::ecs::archetypeRemovalCount(fixture.world) == 0);
  CHECK(oly::ecs::archetypeCount(fixture.world) == 2);
}
