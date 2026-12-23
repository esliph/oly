#include "machines.hpp"

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "components.hpp"
#include "oly/app/controls.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/state_context.hpp"
#include "oly/ecs/diagnostics.hpp"

using oly::app::Engine;
using oly::app::NoStateIndex;
using oly::app::Res;
using oly::app::State;
using oly::app::StateContext;
using oly::app::StateRequest;
using oly::app::StepInfo;
using oly::app::Update;

namespace {

  struct Trace {
    std::vector<std::string> calls;
    std::vector<State> seenGame;
    std::vector<State> seenWaves;
    uint32_t runs = 0;
  };

  void traceHook(StateContext& context) {
    const char* const action = context.entering() ? "enter " : "exit ";

    static_cast<Trace*>(context.userData())->calls.push_back(std::string(action) + std::string(context.name()));
  }

  void seeMachines(Res<Trace> trace, const StepInfo& step) {
    trace->seenGame.push_back(step.state(machines::game));
    trace->seenWaves.push_back(step.state(machines::waves));
  }

  void countRun(Res<Trace> trace) {
    ++trace->runs;
  }

  void requestGameOnly(StateRequest<machines::Game> request) {
    request.request(machines::menu);
  }

  void requestWavesOnly(StateRequest<machines::Waves> request) {
    request.request(machines::intermission);
  }

  struct Fixture {
    oly::ecs::World world;
    Engine engine{world};
    Trace trace;
    double now = 0.0;
    bool started = false;

    explicit Fixture(bool withWaves = false, bool withBoss = false) {
      engine.declareMachine(machines::game);

      if (withWaves) {
        engine.declareMachine(machines::waves);
        engine.bindSubMachine(machines::waves, machines::playing);
      }

      if (withBoss) {
        engine.declareMachine(machines::boss);
        engine.bindSubMachine(machines::boss, machines::assault);
      }
    }

    void hook(State state, const char* name, bool entering) {
      if (entering) {
        engine.onEnter(state, name, traceHook, &trace);
      } else {
        engine.onExit(state, name, traceHook, &trace);
      }
    }

    void step() {
      if (!started) {
        engine.frame(0.0);
        started = true;
      }

      now += 1.0 / 60;
      engine.frame(now);
    }

    void go(State state) {
      engine.requestState(state);
      step();
    }

    State state(oly::app::Machine machine) const {
      return engine.state(machine);
    }
  };

  const State wavesInactive{machines::waves.id, NoStateIndex};

}

TEST_CASE("a root machine starts in its first state on the first frame, with its onEnter hooks") {
  Fixture fixture;

  fixture.hook(machines::menu, "game.menu", true);

  fixture.engine.frame(0.0);

  CHECK(fixture.state(machines::game) == machines::menu);
  CHECK(fixture.trace.calls == std::vector<std::string>{"enter game.menu"});

  fixture.started = true;
  fixture.step();

  CHECK(fixture.state(machines::game) == machines::menu);
  CHECK(fixture.trace.calls == std::vector<std::string>{"enter game.menu"});

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a request before the first frame applies in stage 5 of the first step") {
  Fixture fixture;

  fixture.hook(machines::menu, "game.menu", true);
  fixture.hook(machines::playing, "game.playing", true);

  fixture.engine.requestState(machines::playing);

  fixture.step();

  CHECK(fixture.state(machines::game) == machines::playing);
  CHECK(fixture.trace.calls == std::vector<std::string>{"enter game.menu", "enter game.playing"});

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a sub-machine starts when its parent enters a state it is bound under and stops when the parent leaves it") {
  Fixture fixture(true);

  fixture.step();

  CHECK(fixture.state(machines::game) == machines::menu);
  CHECK(fixture.state(machines::waves) == wavesInactive);

  fixture.go(machines::playing);

  CHECK(fixture.state(machines::waves) == machines::intermission);

  fixture.go(machines::gameOver);

  CHECK(fixture.state(machines::waves) == wavesInactive);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("exit cascades deepest first, then the parent; entry runs the parent, then the children") {
  Fixture fixture(true, true);

  fixture.hook(machines::playing, "game.playing", true);
  fixture.hook(machines::intermission, "waves.intermission", true);
  fixture.hook(machines::assault, "waves.assault", true);
  fixture.hook(machines::idle, "boss.idle", true);

  fixture.hook(machines::playing, "game.playing", false);
  fixture.hook(machines::intermission, "waves.intermission", false);
  fixture.hook(machines::assault, "waves.assault", false);
  fixture.hook(machines::idle, "boss.idle", false);

  fixture.step();

  fixture.go(machines::playing);

  CHECK(fixture.trace.calls == std::vector<std::string>{"enter game.playing", "enter waves.intermission"});

  fixture.trace.calls.clear();
  fixture.go(machines::assault);

  CHECK(fixture.trace.calls == std::vector<std::string>{"exit waves.intermission", "enter waves.assault", "enter boss.idle"});

  fixture.trace.calls.clear();
  fixture.go(machines::gameOver);

  CHECK(fixture.trace.calls == std::vector<std::string>{"exit boss.idle", "exit waves.assault", "exit game.playing"});

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a child bound under both states restarts when its parent moves between them") {
  Fixture fixture;

  fixture.engine.declareMachine(machines::waves);
  fixture.engine.bindSubMachine(machines::waves, machines::menu);
  fixture.engine.bindSubMachine(machines::waves, machines::playing);

  fixture.hook(machines::intermission, "waves.intermission", true);
  fixture.hook(machines::assault, "waves.assault", false);

  fixture.step();

  fixture.go(machines::assault);

  CHECK(fixture.state(machines::waves) == machines::assault);

  fixture.trace.calls.clear();
  fixture.go(machines::playing);

  CHECK(fixture.trace.calls == std::vector<std::string>{"exit waves.assault", "enter waves.intermission"});
  CHECK(fixture.state(machines::waves) == machines::intermission);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a request to a machine that stops in the same step is discarded") {
  Fixture fixture(true);

  fixture.go(machines::playing);

  fixture.engine.requestState(machines::assault);
  fixture.engine.requestState(machines::gameOver);

  fixture.step();

  CHECK(fixture.state(machines::waves) == wavesInactive);

  fixture.go(machines::playing);

  CHECK(fixture.state(machines::waves) == machines::intermission);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("requests of one step apply parent first") {
  Fixture fixture(true);

  fixture.hook(machines::playing, "game.playing", true);
  fixture.hook(machines::intermission, "waves.intermission", true);
  fixture.hook(machines::assault, "waves.assault", true);
  fixture.hook(machines::playing, "game.playing", false);
  fixture.hook(machines::intermission, "waves.intermission", false);

  fixture.go(machines::playing);
  fixture.trace.calls.clear();

  fixture.engine.requestState(machines::assault);
  fixture.engine.requestState(machines::playing);
  fixture.step();

  CHECK(fixture.trace.calls == std::vector<std::string>{"exit waves.intermission", "exit game.playing", "enter game.playing", "enter waves.intermission"});
  CHECK(fixture.state(machines::waves) == machines::intermission);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("inStates is OR within a machine and AND across machines") {
  Fixture fixture(true);

  Trace& trace = fixture.world.insertResource(Trace());

  fixture.engine.addSystem<&countRun>(Update{}, "gated").inStates({machines::menu, machines::playing, machines::assault});

  fixture.step();
  fixture.step();

  CHECK(trace.runs == 0);

  fixture.go(machines::playing);
  fixture.step();

  CHECK(trace.runs == 0);

  fixture.go(machines::assault);
  fixture.step();

  CHECK(trace.runs == 1);

  fixture.go(machines::gameOver);
  fixture.step();

  const uint32_t runsOnLeaving = trace.runs;

  fixture.step();

  CHECK(trace.runs == runsOnLeaving);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("two systems that request two machines in one phase need no order; two that request one machine do") {
  Fixture fixture(true);

  fixture.engine.addSystem<&requestGameOnly>(Update{}, "game");
  fixture.engine.addSystem<&requestWavesOnly>(Update{}, "waves");

  fixture.step();
  fixture.step();

  CHECK(fixture.state(machines::game) == machines::menu);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("StepInfo::state reads each machine; inactive reads NoStateIndex") {
  Fixture fixture(true);

  Trace& trace = fixture.world.insertResource(Trace());

  fixture.engine.addSystem<&seeMachines>(Update{}, "reader");

  fixture.step();
  fixture.go(machines::playing);
  fixture.step();

  REQUIRE(trace.seenGame.size() == 3);

  CHECK(trace.seenGame[0] == machines::menu);
  CHECK(trace.seenWaves[0] == wavesInactive);
  CHECK(trace.seenGame[1] == machines::menu);
  CHECK(trace.seenWaves[1] == wavesInactive);
  CHECK(trace.seenGame[2] == machines::playing);
  CHECK(trace.seenWaves[2] == machines::intermission);

  CHECK_INVARIANTS(fixture.world);
}
