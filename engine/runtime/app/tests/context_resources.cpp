#include <doctest/doctest.h>

#include <cstdint>

#include "components.hpp"
#include "machines.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/handler.hpp"
#include "oly/app/state_context.hpp"
#include "oly/app/task_context.hpp"

using oly::app::Engine;
using oly::app::HandlerContext;
using oly::app::StateContext;
using oly::app::TaskContext;

namespace {

  constexpr uint32_t SpawnCount = 1000;

  struct Ping {
    uint32_t value;
  };

  struct Tally {
    uint32_t value;
  };

  struct Seen {
    Tally* tally = nullptr;
  };

  void addFromHandler(HandlerContext& context) {
    context.resource<Tally>().value += 1;
  }

  void addFromTask(TaskContext& context) {
    context.resource<Tally>().value += 10;
  }

  void addFromHook(StateContext& context) {
    context.resource<Tally>().value += 100;
  }

  void lookUpTally(HandlerContext& context) {
    static_cast<Seen*>(context.userData())->tally = context.tryResource<Tally>();
  }

  void addAfterSpawning(HandlerContext& context) {
    Tally& tally = context.resource<Tally>();

    for (uint32_t index = 0; index < SpawnCount; ++index) {
      context.spawn(A{index});
    }

    tally.value += 1;
  }

  struct Fixture {
    oly::ecs::World world;
    Engine engine{world};

    Fixture() {
      engine.declareEvent<Ping>("Ping");
    }

    void run() {
      engine.frame(0.0);
      engine.frame(1.0 / 60);
    }
  };

}

TEST_CASE("a handler, a task and a state hook change a resource of the World") {
  Fixture fixture;
  const Tally& tally = fixture.world.insertResource(Tally{0});

  fixture.engine.declareMachine(machines::game);
  fixture.engine.on<Ping>("adder", addFromHandler);
  fixture.engine.onEnter(machines::playing, "adder", addFromHook);
  fixture.engine.schedule().after(0.0, addFromTask);
  fixture.engine.emit(Ping{1});
  fixture.engine.requestState(machines::playing);

  fixture.run();

  CHECK(tally.value == 111);
}

TEST_CASE("tryResource gives nullptr with no resource") {
  Fixture fixture;
  Tally stale{0};
  Seen seen{&stale};

  fixture.engine.on<Ping>("looker", lookUpTally, &seen);
  fixture.engine.emit(Ping{1});

  fixture.run();

  CHECK(seen.tally == nullptr);
}

TEST_CASE("tryResource gives the resource of the World") {
  Fixture fixture;
  Tally& tally = fixture.world.insertResource(Tally{0});
  Seen seen;

  fixture.engine.on<Ping>("looker", lookUpTally, &seen);
  fixture.engine.emit(Ping{1});

  fixture.run();

  CHECK(seen.tally == &tally);
}

TEST_CASE("a resource reference stays valid across spawns in a handler") {
  Fixture fixture;
  const Tally& tally = fixture.world.insertResource(Tally{0});

  fixture.engine.on<Ping>("spawner", addAfterSpawning);
  fixture.engine.emit(Ping{1});

  fixture.run();

  CHECK(tally.value == 1);
  CHECK_INVARIANTS(fixture.world);
}
