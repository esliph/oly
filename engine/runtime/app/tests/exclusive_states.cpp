#include <doctest/doctest.h>

#include <stdexcept>
#include <string>
#include <vector>

#include "components.hpp"
#include "machines.hpp"
#include "oly/app/engine.hpp"
#include "oly/ecs/component.hpp"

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
      engine.waitForSimulation();
      return world.get<Health>(patient).value;
    }
  };

  // Two writers of Health with no order: only their states keep them apart.
  struct PairFixture : Fixture {
    SystemId healA;
    SystemId healB;

    explicit PairFixture(const EngineConfig& config = {})
      : Fixture(config),
        healA(engine.addSystem<&healOne>(Update{}, "healA").inStates({machines::menu}).id()),
        healB(engine.addSystem<&healHundred>(Update{}, "healB").inStates({machines::playing}).id()) {}
  };

  void exchangeStates(const EngineConfig& config) {
    PairFixture fixture(config);

    fixture.start();
    fixture.step();
    fixture.engine.setSystemStates(fixture.healA, {machines::playing});
    fixture.engine.setSystemStates(fixture.healB, {machines::menu});
    fixture.step();

    CHECK(fixture.health() == 101);

    fixture.engine.requestState(machines::playing);
    fixture.step();
    fixture.step();

    CHECK(fixture.health() == 202);

    CHECK_INVARIANTS(fixture.world);
  }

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

TEST_CASE("exchanging the states of a pair between two frames passes") {
  exchangeStates({});
}

#if OLY_HAS_THREADS
TEST_CASE("exchanging the states of a pair passes with the pipeline") {
  exchangeStates({.pipelined = true});
}
#endif

// The exception crosses the Engine, which is only safe outside Emscripten; with asserts on, contract_death holds the case.
#if !OLY_ENABLE_ASSERTS && !defined(__EMSCRIPTEN__)

namespace {

  std::string conflictLine(const std::string& first, const std::string& second) {
    const std::string health(oly::ecs::typeInfo(oly::ecs::componentId<Health>()).name);

    return "frame: systems \"" + first + "\" and \"" + second + "\" of phase \"oly::app::Update\" have no order and both access component \"" + health + "\" (" + first + " writes, " + second + " writes); a state restriction changed, so both may run in one state";
  }

  // The text of the exception that left the frame one step ahead, or "none". The clock of the fixture does not move.
  std::string errorOfNextStep(Fixture& fixture) {
    try {
      fixture.engine.frame(fixture.now + fixture.engine.fixedDeltaTime());
    } catch (const std::runtime_error& error) {
      return error.what();
    }

    return "none";
  }

  void failAndRecover(const EngineConfig& config, void (*makeCoincide)(PairFixture&)) {
    PairFixture fixture(config);

    fixture.start();
    fixture.step();
    // No wait before this call: with the pipeline it finds the launched step still running.
    makeCoincide(fixture);

    const double time = fixture.engine.time();

    trace.clear();

    CHECK(errorOfNextStep(fixture) == conflictLine("healA", "healB"));
    CHECK(errorOfNextStep(fixture) == conflictLine("healA", "healB"));
    CHECK(trace.empty());
    CHECK(fixture.engine.time() == time);
    CHECK(fixture.health() == 1);

    fixture.engine.setSystemStates(fixture.healB, {machines::playing});
    fixture.step();

    CHECK(fixture.health() == 2);
    CHECK(fixture.engine.time() > time);
    CHECK(fixture.engine.state(machines::game).index == machines::menu.index);

    CHECK_INVARIANTS(fixture.world);
  }

}

TEST_CASE("a restriction change that makes a pair coincide fails every frame until it is corrected") {
  failAndRecover({}, [](PairFixture& fixture) { fixture.engine.setSystemStates(fixture.healB, {machines::menu}); });
}

TEST_CASE("removing a restriction of a pair fails as an overlap does") {
  failAndRecover({}, [](PairFixture& fixture) { fixture.engine.setSystemStates(fixture.healB, {}); });
  failAndRecover({}, [](PairFixture& fixture) { fixture.engine.setSystemStateMask(fixture.healB, machines::game, 0); });
}

TEST_CASE("a hidden Engine fails on an overlap too") {
  PairFixture fixture;

  fixture.start();
  fixture.engine.setHidden(true);
  fixture.engine.setSystemStates(fixture.healB, {machines::menu});

  CHECK(errorOfNextStep(fixture) == conflictLine("healA", "healB"));

  fixture.engine.setSystemStates(fixture.healB, {machines::playing});

  CHECK(errorOfNextStep(fixture) == "none");
}

#if OLY_HAS_THREADS
TEST_CASE("an overlap set while pipelined steps run fails the next frame") {
  failAndRecover({.pipelined = true}, [](PairFixture& fixture) { fixture.engine.setSystemStates(fixture.healB, {machines::menu}); });
}
#endif

TEST_CASE("every pair that coincides has its line") {
  PairFixture fixture;
  const SystemId healC = fixture.engine.addSystem<&healOne>(Update{}, "healC").inStates({machines::gameOver}).id();

  fixture.start();
  fixture.engine.setSystemStates(fixture.healB, {machines::menu});
  fixture.engine.setSystemStates(healC, {machines::menu});

  CHECK(errorOfNextStep(fixture) == conflictLine("healA", "healB") + "\n" + conflictLine("healA", "healC") + "\n" + conflictLine("healB", "healC"));
}

#endif
