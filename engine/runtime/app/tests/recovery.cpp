// The C++ exception crosses the Engine, which is only safe outside Emscripten (without -fwasm-exceptions).
// The real case, a JS exception, is covered by the TS tests.
#if !defined(__EMSCRIPTEN__)
#include <doctest/doctest.h>

#include <stdexcept>

#include "components.hpp"
#include "log.hpp"
#include "machines.hpp"
#include "oly/app/controls.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/handler.hpp"
#include "oly/app/state_context.hpp"
#include "oly/app/task_context.hpp"

using oly::app::Commands;
using oly::app::Engine;
using oly::app::HandlerContext;
using oly::app::Res;
using oly::app::StateRequest;
using oly::app::TaskContext;
using oly::app::Update;

namespace {
  struct Shared {
    oly::ecs::Entity entity;
    int calls = 0;
    int stepsAfterFailure = 0;
  };

  void spawnThenThrowOnce(Res<Shared> shared, Commands commands) {
    ++shared->calls;

    if (shared->calls == 1) {
      shared->entity = commands.spawn();
      throw std::runtime_error("boom");
    }

    ++shared->stepsAfterFailure;
  }

  struct TaskCounts {
    int everyRuns = 0;
    int childRuns = 0;
  };

  void countChild(TaskContext& context) {
    ++context.payload<TaskCounts*>()->childRuns;
  }

  void scheduleChildThenThrowOnce(TaskContext& context) {
    TaskCounts* counts = context.payload<TaskCounts*>();
    ++counts->everyRuns;

    if (counts->everyRuns == 1) {
      context.schedule().after(0.0, countChild, counts);
      throw std::runtime_error("boom");
    }
  }

  struct Ping {
    uint32_t value;
  };
  struct Echo {
    uint32_t depth;
  };

  struct EventShared {
    int throwerCalls = 0;
    int echoes = 0;
  };

  void emitEchoThenThrowOnce(HandlerContext& context) {
    EventShared& shared = *static_cast<EventShared*>(context.userData());
    ++shared.throwerCalls;

    context.emit(Echo{0});

    if (shared.throwerCalls == 1) {
      throw std::runtime_error("boom");
    }
  }

  void countEchoes(HandlerContext& context) {
    static_cast<EventShared*>(context.userData())->echoes += static_cast<int>(context.eventCount());
  }

  struct StateShared {
    oly::app::State target{};
    int calls = 0;
  };

  void requestThenThrowOnSecondCall(Res<StateShared> shared, StateRequest<machines::Game> stateRequest) {
    ++shared->calls;

    if (shared->calls == 2) {
      stateRequest.request(shared->target);
      throw std::runtime_error("boom");
    }
  }

  void throwHook(oly::app::StateContext&) {
    throw std::runtime_error("boom");
  }

  void countHook(oly::app::StateContext& context) {
    ++static_cast<StateShared*>(context.userData())->calls;
  }

  void spawnHook(oly::app::StateContext& context) {
    *static_cast<oly::ecs::Entity*>(context.userData()) = context.spawn();
  }
}

TEST_CASE("exception in a system leaves the deferred spawn unapplied") {
  oly::ecs::World world;
  Engine engine(world);
  Shared& shared = world.insertResource(Shared());
  engine.addSystem<&spawnThenThrowOnce>(Update{}, "thrower");
  engine.frame(0.0);

  CHECK_THROWS(engine.frame(1.0 / 60));

  CHECK(!world.isAlive(shared.entity));
  CHECK_INVARIANTS(world);
}

TEST_CASE("frame after the exception only records the time and the next one runs again") {
  oly::ecs::World world;
  Engine engine(world);
  Shared& shared = world.insertResource(Shared());
  engine.addSystem<&spawnThenThrowOnce>(Update{}, "thrower");
  engine.frame(0.0);
  CHECK_THROWS(engine.frame(1.0 / 60));

  engine.frame(2.0 / 60);
  engine.frame(3.0 / 60);

  CHECK(shared.stepsAfterFailure == 1);
  CHECK_INVARIANTS(world);
}

TEST_CASE("tasks survive recovery, including those created before the exception") {
  oly::ecs::World world;
  Engine engine(world);
  TaskCounts counts;
  TaskCounts* countsPointer = &counts;
  const auto handle = engine.schedule().every(1.0 / 60, scheduleChildThenThrowOnce, countsPointer);
  engine.frame(0.0);
  engine.frame(1.0 / 60);
  CHECK_THROWS(engine.frame(2.0 / 60));

  engine.frame(3.0 / 60);

  CHECK(engine.schedule().isPending(handle));
  CHECK(engine.schedule().pendingCount() == 2);

  for (int step = 4; step < 8; ++step) {
    engine.frame(static_cast<double>(step) / 60);
  }

  CHECK(counts.everyRuns > 1);
  CHECK(counts.childRuns == 1);
  CHECK(engine.schedule().isPending(handle));
  CHECK_INVARIANTS(world);
}

TEST_CASE("exception in a handler discards the pending events in the next frame") {
  oly::ecs::World world;
  Engine engine(world);
  EventShared shared;
  engine.declareEvent<Ping>();
  engine.declareEvent<Echo>();
  engine.on<Ping>("thrower", emitEchoThenThrowOnce, &shared);
  engine.on<Echo>("echo", countEchoes, &shared);
  engine.frame(0.0);
  engine.emit(Ping{1});

  CHECK_THROWS(engine.frame(1.0 / 60));
  engine.frame(2.0 / 60);
  engine.frame(3.0 / 60);

  CHECK(shared.echoes == 0);

  engine.emit(Ping{2});
  engine.frame(4.0 / 60);

  CHECK(shared.echoes == 1);
  CHECK_INVARIANTS(world);
}

TEST_CASE("recovery discards the pending request") {
  oly::ecs::World world;
  Engine engine(world);
  StateShared& shared = world.insertResource(StateShared());
  engine.declareMachine(machines::game);
  const auto first = machines::menu;
  shared.target = machines::playing;
  engine.addSystem<&requestThenThrowOnSecondCall>(Update{}, "requester");
  engine.requestState(first);
  engine.frame(0.0);
  engine.frame(1.0 / 60);

  CHECK_THROWS(engine.frame(2.0 / 60));
  engine.frame(3.0 / 60);
  engine.frame(4.0 / 60);
  engine.frame(5.0 / 60);

  CHECK(engine.state(machines::game) == first);
  CHECK_INVARIANTS(world);
}

TEST_CASE("exception in onExit: the state does not change") {
  oly::ecs::World world;
  Engine engine(world);
  engine.declareMachine(machines::game);
  const auto first = machines::menu;
  const auto second = machines::playing;
  engine.onExit(first, "thrower", throwHook);
  engine.requestState(first);
  engine.frame(0.0);
  engine.frame(1.0 / 60);
  engine.requestState(second);

  CHECK_THROWS(engine.frame(2.0 / 60));

  CHECK(engine.state(machines::game) == first);
  CHECK_INVARIANTS(world);
}

TEST_CASE("exception in onEnter: the state is already the new one and the following hooks do not run") {
  oly::ecs::World world;
  Engine engine(world);
  StateShared shared;
  engine.declareMachine(machines::game);
  const auto first = machines::menu;
  engine.onEnter(first, "thrower", throwHook);
  engine.onEnter(first, "second", countHook, &shared);
  engine.requestState(first);
  engine.frame(0.0);

  CHECK_THROWS(engine.frame(1.0 / 60));

  CHECK(engine.state(machines::game) == first);
  CHECK(shared.calls == 0);
  CHECK_INVARIANTS(world);
}

TEST_CASE("exception in onExit does not clear the scope") {
  oly::ecs::World world;
  Engine engine(world);
  oly::ecs::Entity scoped{};
  engine.declareMachine(machines::game);
  const auto first = machines::menu;
  const auto second = machines::playing;
  engine.onEnter(first, "spawner", spawnHook, &scoped);
  engine.onExit(first, "thrower", throwHook);
  engine.requestState(first);
  engine.frame(0.0);
  engine.frame(1.0 / 60);
  engine.requestState(second);

  CHECK_THROWS(engine.frame(2.0 / 60));

  CHECK(world.isAlive(scoped));
  CHECK_INVARIANTS(world);
}
#endif
