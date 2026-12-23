#include <doctest/doctest.h>

#include <cstdint>

#include "components.hpp"
#include "log.hpp"
#include "machines.hpp"
#include "oly/app/controls.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/machine.hpp"
#include "oly/app/state_context.hpp"
#include "oly/app/task_context.hpp"
#include "oly/ecs/diagnostics.hpp"

using oly::app::Commands;
using oly::app::Engine;
using oly::app::HandlerContext;
using oly::app::Machine;
using oly::app::Res;
using oly::app::Scheduler;
using oly::app::State;
using oly::app::StateContext;
using oly::app::StateRequest;
using oly::app::TaskContext;
using oly::app::TaskHandle;
using oly::app::Update;
using oly::ecs::Entity;

namespace {

  struct Ping {
    uint32_t value;
  };

  struct Cited {
    Entity entity;
  };

  struct Created {
    Entity fromSystem;
    Entity fromHandler;
    Entity fromTask;
    Entity fromHook;
    bool armed = false;
  };

  struct Counter {
    int* count;
  };

  struct DiscardingEngine {
    Engine* engine;
    int* count;
  };

  struct ScopedSpawn {
    Entity* entity;
    Machine machine;
  };

  struct Fixture {
    oly::ecs::World world;
    Engine engine{world};
    State menu = machines::menu;
    State playing = machines::playing;
    State gameOver = machines::gameOver;
    double now = 0.0;

    bool started = false;

    explicit Fixture(bool withWaves = false) {
      engine.declareMachine(machines::game);

      if (withWaves) {
        engine.declareMachine(machines::waves);
        engine.bindSubMachine(machines::waves, machines::playing);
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

    void switchTo(State state) {
      engine.requestState(state);
      step();
    }

    bool tagged(Entity entity, Machine machine) const {
      return world.hasById(entity, oly::app::machineScopeTag(machine));
    }
  };

  void noopTask(TaskContext&) {}

  void countDiscard(void* payload) {
    ++*static_cast<Counter*>(payload)->count;
  }

  void discardAndSchedule(void* payload) {
    const DiscardingEngine& discarding = *static_cast<DiscardingEngine*>(payload);

    ++*discarding.count;

    const TaskHandle task = discarding.engine->schedule().after(10.0, noopTask, Counter{discarding.count}, countDiscard);

    discarding.engine->schedule().scopeTo(task, machines::game);
  }

  void spawnFromSystem(Res<Created> created, Commands commands) {
    if (created->armed) {
      created->armed = false;
      created->fromSystem = commands.spawn();
    }
  }

  void spawnFromHandler(HandlerContext& context) {
    static_cast<Created*>(context.userData())->fromHandler = context.spawn();
  }

  void spawnFromTask(TaskContext& context) {
    *context.payload<Entity*>() = context.spawn();
  }

  void spawnScopedFromTask(TaskContext& context) {
    const ScopedSpawn spawn = context.payload<ScopedSpawn>();

    *spawn.entity = context.spawn(Position{1.0f, 2.0f});
    context.scopeTo(*spawn.entity, spawn.machine);
  }

  void spawnFromHook(StateContext& context) {
    static_cast<Created*>(context.userData())->fromHook = context.spawn();
  }

  struct ScopeFromSystem {
    Entity entity;
    State target{};
    bool armed = false;
  };

  void spawnScopeAndRequestFromSystem(Res<ScopeFromSystem> state, Commands commands, StateRequest<machines::Game> stateRequest) {
    if (!state->armed) {
      return;
    }

    state->armed = false;
    state->entity = commands.spawn();
    commands.scopeTo(state->entity, machines::game);
    stateRequest.request(state->target);
  }

  void spawnAndScopeFromSystem(Res<Created> created, Commands commands) {
    if (created->armed) {
      created->armed = false;
      created->fromSystem = commands.spawn();
      commands.scopeTo(created->fromSystem, machines::game);
    }
  }

  void spawnAndScopeFromHandler(HandlerContext& context) {
    Created& created = *static_cast<Created*>(context.userData());

    created.fromHandler = context.spawn();
    context.scopeTo(created.fromHandler, machines::game);
  }

  void spawnAndScopeFromHook(StateContext& context) {
    Created& created = *static_cast<Created*>(context.userData());

    created.fromHook = context.spawn();
    context.scopeTo(created.fromHook, machines::game);
  }

  struct Link {
    Entity next;
  };

  struct Cascade {
    Entity parent;
    Entity child;
    int observerRuns = 0;
    bool childAliveWhenObserverRan = false; // the cleanup destroyed the parent first, so the child skip is exercised
  };

  void spawnParentAndChild(StateContext& context) {
    Cascade& cascade = *static_cast<Cascade*>(context.userData());

    cascade.parent = context.spawn(Link{});
    cascade.child = context.spawn(Position{});
    context.scopeTo(cascade.parent, machines::game);
    context.scopeTo(cascade.child, machines::game);
  }

  void destroyLinked(oly::ecs::ObserverContext& context) {
    Cascade& cascade = *static_cast<Cascade*>(context.userData());
    const Entity next = context.world().get<Link>(context.entity()).next;

    ++cascade.observerRuns;
    cascade.childAliveWhenObserverRan = context.world().isAlive(next);
    context.commands().destroy(next);
  }

  struct ExitEnter {
    Entity fromExit;
    Entity fromEnter;
    int exitDiscards = 0;
    int enterDiscards = 0;
  };

  void spawnAndScheduleOnExit(StateContext& context) {
    ExitEnter& shared = *static_cast<ExitEnter*>(context.userData());

    shared.fromExit = context.spawn();
    context.scopeTo(shared.fromExit, machines::game);

    const TaskHandle task = context.schedule().after(10.0, noopTask, Counter{&shared.exitDiscards}, countDiscard);

    context.schedule().scopeTo(task, machines::game);
  }

  void spawnAndScheduleOnEnter(StateContext& context) {
    ExitEnter& shared = *static_cast<ExitEnter*>(context.userData());

    shared.fromEnter = context.spawn();
    context.scopeTo(shared.fromEnter, machines::game);

    const TaskHandle task = context.schedule().after(10.0, noopTask, Counter{&shared.enterDiscards}, countDiscard);

    context.schedule().scopeTo(task, machines::game);
  }

  struct CitationProbe {
    Entity cited;
    bool sawDead = false;
    bool received = false;
  };

  void emitCitationOnExit(StateContext& context) {
    context.emit(Cited{static_cast<CitationProbe*>(context.userData())->cited});
  }

  void recordCitation(HandlerContext& context) {
    CitationProbe& probe = *static_cast<CitationProbe*>(context.userData());

    probe.received = true;
    probe.sawDead = !context.isAlive(context.events<Cited>()[0].entity);
  }

  void spawnThreeAndRepeat(StateContext& context) {
    for (int index = 0; index < 3; ++index) {
      context.scopeTo(context.spawn(Position{}), machines::game);
    }

    const TaskHandle repeating = context.schedule().every(1.0, noopTask);

    context.schedule().scopeTo(repeating, machines::game);
  }

}

TEST_CASE("spawns are born unscoped while a machine is active") {
  Fixture fixture;
  Created& created = fixture.world.insertResource(Created());
  Entity fromTask{};

  fixture.engine.declareEvent<Ping>("Ping");
  fixture.engine.addSystem<&spawnFromSystem>(Update{}, "spawner");
  fixture.engine.on<Ping>("spawner", spawnFromHandler, &created);
  fixture.engine.onEnter(fixture.menu, "spawner", spawnFromHook, &created);
  fixture.switchTo(fixture.menu);
  created.armed = true;
  fixture.engine.emit(Ping{1});
  fixture.engine.schedule().after(0.0, spawnFromTask, &fromTask);

  const TaskHandle task = fixture.engine.schedule().after(10.0, noopTask);
  const Entity setup = fixture.world.spawn(Position{});

  fixture.step();
  fixture.switchTo(fixture.playing);

  for (const Entity entity : {created.fromSystem, created.fromHandler, fromTask, created.fromHook, setup}) {
    CHECK(fixture.world.isAlive(entity));
    CHECK(!fixture.tagged(entity, machines::game));
  }

  CHECK(fixture.engine.schedule().isPending(task));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("an entity scoped to a machine is destroyed when the machine changes state") {
  Fixture fixture;
  Created& created = fixture.world.insertResource(Created());
  Entity fromTask{};

  fixture.engine.declareEvent<Ping>("Ping");
  fixture.engine.addSystem<&spawnAndScopeFromSystem>(Update{}, "spawner");
  fixture.engine.on<Ping>("spawner", spawnAndScopeFromHandler, &created);
  fixture.engine.onEnter(fixture.menu, "spawner", spawnAndScopeFromHook, &created);
  fixture.switchTo(fixture.menu);
  created.armed = true;
  fixture.engine.emit(Ping{1});
  fixture.engine.schedule().after(0.0, spawnScopedFromTask, ScopedSpawn{&fromTask, machines::game});

  fixture.step();

  CHECK(fixture.world.isAlive(created.fromSystem));
  CHECK(fixture.world.isAlive(created.fromHandler));
  CHECK(fixture.world.isAlive(fromTask));
  CHECK(fixture.world.isAlive(created.fromHook));
  CHECK(fixture.tagged(fromTask, machines::game));

  fixture.switchTo(fixture.playing);

  CHECK(!fixture.world.isAlive(created.fromSystem));
  CHECK(!fixture.world.isAlive(created.fromHandler));
  CHECK(!fixture.world.isAlive(fromTask));
  CHECK(!fixture.world.isAlive(created.fromHook));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("an entity scoped to a sub-machine is destroyed when the parent's cascade stops it") {
  Fixture fixture(true);
  Entity entity{};

  fixture.switchTo(fixture.playing);
  fixture.engine.schedule().after(0.0, spawnScopedFromTask, ScopedSpawn{&entity, machines::waves});
  fixture.step();

  CHECK(fixture.world.isAlive(entity));

  fixture.switchTo(fixture.gameOver);

  CHECK(!fixture.world.isAlive(entity));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("an entity scoped to one machine survives another machine's change") {
  Fixture fixture(true);
  Entity ofGame{};
  Entity ofWaves{};

  fixture.switchTo(fixture.playing);
  fixture.engine.schedule().after(0.0, spawnScopedFromTask, ScopedSpawn{&ofGame, machines::game});
  fixture.engine.schedule().after(0.0, spawnScopedFromTask, ScopedSpawn{&ofWaves, machines::waves});
  fixture.step();

  fixture.switchTo(machines::assault);

  CHECK(fixture.world.isAlive(ofGame));
  CHECK(!fixture.world.isAlive(ofWaves));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("scopeTo in a system in the step of a change: the tag lands at the flush and the entity goes at stage 5") {
  Fixture fixture;
  ScopeFromSystem& state = fixture.world.insertResource(ScopeFromSystem());

  state.target = fixture.playing;
  fixture.engine.addSystem<&spawnScopeAndRequestFromSystem>(Update{}, "spawner");
  fixture.switchTo(fixture.menu);
  state.armed = true;

  fixture.step();

  CHECK(fixture.engine.state(machines::game) == fixture.playing);
  CHECK(!fixture.world.isAlive(state.entity));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a task scoped to a machine is cancelled with discard once; an unscoped one stays") {
  Fixture fixture;
  int discards = 0;

  fixture.switchTo(fixture.menu);

  Scheduler& schedule = fixture.engine.schedule();
  const TaskHandle scoped = schedule.after(10.0, noopTask, Counter{&discards}, countDiscard);
  const TaskHandle unscoped = schedule.after(10.0, noopTask, Counter{&discards}, countDiscard);
  const TaskHandle finished = schedule.after(0.0, noopTask);

  fixture.step();

  const bool scopedPending = schedule.scopeTo(scoped, machines::game);
  const bool finishedPending = schedule.scopeTo(finished, machines::game);

  fixture.switchTo(fixture.playing);

  CHECK(scopedPending);
  CHECK(!finishedPending);
  CHECK(discards == 1);
  CHECK(!schedule.isPending(scoped));
  CHECK(schedule.isPending(unscoped));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a discard that schedules a scoped task during the cleanup is also cancelled") {
  Fixture fixture;
  int discards = 0;

  fixture.switchTo(fixture.menu);

  const TaskHandle task = fixture.engine.schedule().after(10.0, noopTask, DiscardingEngine{&fixture.engine, &discards}, discardAndSchedule);

  fixture.engine.schedule().scopeTo(task, machines::game);

  fixture.switchTo(fixture.playing);

  CHECK(discards == 2);
  CHECK(fixture.engine.schedule().pendingCount() == 0);
}

TEST_CASE("what onExit scopes is cleared on the same change; what onEnter scopes stays until the next change") {
  Fixture fixture;
  ExitEnter shared;

  fixture.engine.onExit(fixture.menu, "exit", spawnAndScheduleOnExit, &shared);
  fixture.engine.onEnter(fixture.playing, "enter", spawnAndScheduleOnEnter, &shared);
  fixture.step();

  fixture.switchTo(fixture.playing);

  CHECK(!fixture.world.isAlive(shared.fromExit));
  CHECK(shared.exitDiscards == 1);
  CHECK(fixture.world.isAlive(shared.fromEnter));
  CHECK(shared.enterDiscards == 0);

  fixture.switchTo(fixture.gameOver);

  CHECK(!fixture.world.isAlive(shared.fromEnter));
  CHECK(shared.enterDiscards == 1);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("an event emitted in onExit about a scoped entity arrives with the entity already destroyed") {
  Fixture fixture;
  CitationProbe probe;

  fixture.engine.declareEvent<Cited>("Cited");
  fixture.engine.on<Cited>("recorder", recordCitation, &probe);
  fixture.engine.onExit(fixture.menu, "emitter", emitCitationOnExit, &probe);
  fixture.switchTo(fixture.menu);
  fixture.engine.schedule().after(0.0, spawnScopedFromTask, ScopedSpawn{&probe.cited, machines::game});
  fixture.step();

  fixture.switchTo(fixture.playing);

  CHECK(probe.received);
  CHECK(probe.sawDead);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("playing → gameOver → playing with no leftovers in the World") {
  Fixture fixture;

  fixture.engine.onEnter(fixture.playing, "populate", spawnThreeAndRepeat);
  fixture.world.spawn(Position{});
  fixture.world.spawn(Position{});
  fixture.switchTo(fixture.menu);

  fixture.switchTo(fixture.playing);
  fixture.switchTo(fixture.gameOver);
  fixture.switchTo(fixture.playing);

  CHECK(oly::ecs::stats(fixture.world).liveEntities == 3 + 2);
  CHECK(fixture.engine.schedule().pendingCount() == 1);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("the scope cleanup runs on remove observers and tolerates a cascade") {
  Fixture fixture;
  Cascade cascade;

  fixture.world.onRemove<Link>(&destroyLinked, &cascade);
  fixture.engine.onEnter(fixture.menu, "spawner", spawnParentAndChild, &cascade);
  fixture.step();
  fixture.world.get<Link>(cascade.parent).next = cascade.child;

  fixture.switchTo(fixture.playing);

  CHECK(!fixture.world.isAlive(cascade.parent));
  CHECK(!fixture.world.isAlive(cascade.child));
  CHECK(cascade.observerRuns == 1);
  CHECK(cascade.childAliveWhenObserverRan);

  CHECK_INVARIANTS(fixture.world);
}
