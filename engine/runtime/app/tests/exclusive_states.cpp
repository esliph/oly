#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "components.hpp"
#include "machines.hpp"
#include "oly/app/engine.hpp"

using oly::app::Engine;
using oly::app::EngineConfig;
using oly::app::Extract;
using oly::app::FrameRes;
using oly::app::Query;
using oly::app::RebuildDerived;
using oly::app::Render;
using oly::app::SystemId;
using oly::app::SystemInfo;
using oly::app::Update;

namespace {

  struct Health {
    int value = 0;
  };

  struct Tally {
    int renders = 0;
  };

  std::vector<std::string> trace;

  void healOne(const SystemInfo& self, Query<Health> query) {
    trace.emplace_back(self.name);
    query.each([](Health& health) { health.value += 1; });
  }

  void healHundred(const SystemInfo& self, Query<Health> query) {
    trace.emplace_back(self.name);
    query.each([](Health& health) { health.value += 100; });
  }

  void touchWorld(const SystemInfo& self, oly::ecs::World&) {
    trace.emplace_back(self.name);
  }

  void countRender(const SystemInfo& self, FrameRes<Tally> tally) {
    trace.emplace_back(self.name);
    ++tally->renders;
  }

  struct Fixture {
    oly::ecs::World world;
    Engine engine;
    oly::ecs::Entity patient;
    double now = 0.0;

    explicit Fixture(const EngineConfig& config = {})
      : engine(world, config) {
      trace.clear();
      engine.declareMachine(machines::game);
      patient = world.spawn(Health{});
    }

    void start() {
      engine.frame(now);
    }

    void step() {
      now += engine.fixedDeltaTime();
      engine.frame(now);
    }

    int health() {
      return world.get<Health>(patient).value;
    }
  };

}

TEST_CASE("systems of disjoint states need no order in any schedule") {
  Fixture fixture;
  fixture.engine.insertFrameResource(Tally{});

  fixture.engine.addSystem<&healOne>(Update{}, "menuStep").inStates({machines::menu});
  fixture.engine.addSystem<&healOne>(Update{}, "playStep").inStates({machines::playing});
  fixture.engine.addSystem<&healOne>(RebuildDerived{}, "menuRebuild").inStates({machines::menu});
  fixture.engine.addSystem<&healOne>(RebuildDerived{}, "playRebuild").inStates({machines::playing});
  fixture.engine.addSystem<&touchWorld>(Extract{}, "menuExtract").inStates({machines::menu});
  fixture.engine.addSystem<&touchWorld>(Extract{}, "playExtract").inStates({machines::playing});
  fixture.engine.addSystem<&countRender>(Render{}, "menuRender").inStates({machines::menu});
  fixture.engine.addSystem<&countRender>(Render{}, "playRender").inStates({machines::playing});

  fixture.start();

  CHECK(trace == std::vector<std::string>{"menuExtract", "menuRender"});

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("each system of a disjoint pair runs in its own state") {
  Fixture fixture;

  fixture.engine.addSystem<&healOne>(Update{}, "menuHeal").inStates({machines::menu});
  fixture.engine.addSystem<&healHundred>(Update{}, "playHeal").inStates({machines::playing});

  fixture.start();
  fixture.step();
  fixture.step();
  fixture.engine.requestState(machines::playing);
  fixture.step();
  fixture.step();

  // The change applies at the end of the third step, which menuHeal still runs.
  CHECK(fixture.health() == 103);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("setSystemStateMask exempts a pair as inStates does") {
  Fixture fixture;

  const SystemId menuHeal = fixture.engine.addSystem<&healOne>(Update{}, "menuHeal").id();
  const SystemId playHeal = fixture.engine.addSystem<&healHundred>(Update{}, "playHeal").id();

  fixture.engine.setSystemStateMask(menuHeal, machines::game, 0b001);
  fixture.engine.setSystemStateMask(playHeal, machines::game, 0b010);

  fixture.start();
  fixture.step();

  CHECK(fixture.health() == 1);

  CHECK_INVARIANTS(fixture.world);
}
