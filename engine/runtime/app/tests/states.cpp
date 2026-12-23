#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "components.hpp"
#include "log.hpp"
#include "machines.hpp"
#include "oly/app/controls.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/state_context.hpp"
#include "oly/app/task_context.hpp"

using oly::app::Engine;
using oly::app::EngineConfig;
using oly::app::Events;
using oly::app::Extract;
using oly::app::FrameRes;
using oly::app::HandlerContext;
using oly::app::NoStateIndex;
using oly::app::Render;
using oly::app::Res;
using oly::app::State;
using oly::app::StateContext;
using oly::app::StateRequest;
using oly::app::StepInfo;
using oly::app::SystemInfo;
using oly::app::TaskContext;
using oly::app::Update;

namespace {

  struct Ping {
    uint32_t value;
  };

  // The state of the machine game that no state is: what state(game) reads while the machine is not active.
  const State inactive{machines::game.id, NoStateIndex};

  struct Probe {
    Log log;
    std::vector<State> froms;
    std::vector<State> tos;
    std::vector<State> seen;
    State next = inactive;
    State requestWhen = inactive;
  };

  void recordHook(StateContext& context) {
    Probe& probe = *static_cast<Probe*>(context.userData());
    const char* prefix = context.entering() ? "enter:" : "exit:";

    probe.log.calls.push_back(std::string(prefix) + std::string(context.name()));
    probe.froms.push_back(context.fromState());
    probe.tos.push_back(context.toState());
  }

  void requestNextHook(StateContext& context) {
    context.requestState(static_cast<Probe*>(context.userData())->next);
  }

  void emitPingHook(StateContext& context) {
    context.emit(Ping{1});
  }

  void emitPingSystem(Events<Ping> pings) {
    pings.emit(Ping{1});
  }

  void recordProbeName(Res<Probe> probe, const SystemInfo& self, const StepInfo& step) {
    recordName(Res<Log>(&probe->log), self, step);
  }

  void recordHandlerTime(HandlerContext& context) {
    static_cast<Log*>(context.userData())->times.push_back(context.time());
  }

  void countPings(HandlerContext& context) {
    static_cast<Log*>(context.userData())->calls.push_back("handler");
  }

  void requestWhenSeen(Res<Probe> probe, const StepInfo& step, StateRequest<machines::Game> stateRequest) {
    probe->seen.push_back(step.state(machines::game));

    if (step.state(machines::game) == probe->requestWhen) {
      stateRequest.request(probe->next);
    }
  }

  void seeAndRequestSystem(Res<Probe> probe, const StepInfo& step, StateRequest<machines::Game> stateRequest) {
    probe->seen.push_back(step.state(machines::game));
    stateRequest.request(probe->next);
  }

  template <class Context>
  void seeAndRequest(Context& context) {
    Probe& probe = *static_cast<Probe*>(context.userData());

    probe.seen.push_back(context.state(machines::game));
    context.requestState(probe.next);
  }

  void seeAndRequestTask(TaskContext& context) {
    Probe& probe = *context.payload<Probe*>();

    probe.seen.push_back(context.state(machines::game));
    context.requestState(probe.next);
  }

  struct Fixture {
    oly::ecs::World world;
    Engine engine;
    Probe& probe = world.insertResource(Probe());
    State menu = machines::menu;
    State playing = machines::playing;
    State gameOver = machines::gameOver;
    double now = 0.0;

    explicit Fixture(EngineConfig config = {})
      : engine(world, config) {
      engine.declareMachine(machines::game);
    }

    void start() {
      engine.frame(0.0);
    }

    void step() {
      now += 1.0 / 60;
      engine.frame(now);
    }

    void enter(State state) {
      engine.requestState(state);
      step();
      probe = Probe{};
    }
  };

}

OLY_STATE_HOOK(namedEnter) {}

TEST_CASE("the initial state enters on the first frame; inState systems run from the first step") {
  Fixture fixture;

  fixture.engine.onEnter(fixture.menu, "menu", recordHook, &fixture.probe);
  fixture.engine.addSystem<&recordProbeName>(Update{}, "menuSystem").inStates({fixture.menu});

  fixture.start();

  CHECK(fixture.probe.log.calls == std::vector<std::string>{"enter:menu"});
  CHECK(fixture.probe.froms == std::vector<State>{inactive});
  CHECK(fixture.probe.tos == std::vector<State>{fixture.menu});

  fixture.step();

  CHECK(fixture.probe.log.count("menuSystem") == 1);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("state() only changes in stage 5") {
  Fixture fixture;

  fixture.engine.addSystem<&requestWhenSeen>(Update{}, "requester");
  fixture.probe.requestWhen = fixture.playing;
  fixture.probe.next = fixture.gameOver;
  fixture.start();
  fixture.engine.requestState(fixture.playing);
  fixture.step();
  fixture.probe.seen.clear();

  fixture.step();

  CHECK(fixture.probe.seen == std::vector<State>{fixture.playing});
  CHECK(fixture.engine.state(machines::game) == fixture.gameOver);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("onExit before onEnter, each in registration order, with fromState and toState") {
  Fixture fixture;

  fixture.engine.onEnter(fixture.playing, "b1", recordHook, &fixture.probe);
  fixture.engine.onExit(fixture.menu, "a1", recordHook, &fixture.probe);
  fixture.engine.onEnter(fixture.playing, "b2", recordHook, &fixture.probe);
  fixture.engine.onExit(fixture.menu, "a2", recordHook, &fixture.probe);
  fixture.start();
  fixture.enter(fixture.menu);

  fixture.engine.requestState(fixture.playing);
  fixture.step();

  CHECK(fixture.probe.log.calls == std::vector<std::string>{"exit:a1", "exit:a2", "enter:b1", "enter:b2"});
  CHECK(fixture.probe.froms == std::vector<State>(4, fixture.menu));
  CHECK(fixture.probe.tos == std::vector<State>(4, fixture.playing));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("two requests in the same step: the last one wins") {
  Fixture fixture;

  fixture.engine.onEnter(fixture.menu, "menu", recordHook, &fixture.probe);
  fixture.start();

  fixture.engine.requestState(fixture.menu);
  fixture.engine.requestState(fixture.playing);
  fixture.step();

  CHECK(fixture.engine.state(machines::game) == fixture.playing);
  CHECK(fixture.probe.log.calls == std::vector<std::string>{"enter:menu"});

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("reentry runs onExit and onEnter of the same state") {
  Fixture fixture;

  fixture.engine.onEnter(fixture.playing, "playing", recordHook, &fixture.probe);
  fixture.engine.onExit(fixture.playing, "playing", recordHook, &fixture.probe);
  fixture.start();
  fixture.enter(fixture.playing);

  fixture.engine.requestState(fixture.playing);
  fixture.step();

  CHECK(fixture.probe.log.calls == std::vector<std::string>{"exit:playing", "enter:playing"});

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("request made in a hook takes effect in the next step") {
  Fixture fixture;

  fixture.probe.next = fixture.gameOver;
  fixture.engine.onEnter(fixture.playing, "playing", requestNextHook, &fixture.probe);
  fixture.start();
  fixture.engine.requestState(fixture.playing);

  fixture.step();

  CHECK(fixture.engine.state(machines::game) == fixture.playing);

  fixture.step();

  CHECK(fixture.engine.state(machines::game) == fixture.gameOver);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("change in a paused step happens and does not touch the pause") {
  Fixture fixture;

  fixture.start();
  fixture.engine.pause();
  fixture.engine.requestState(fixture.playing);

  fixture.step();

  CHECK(fixture.engine.state(machines::game) == fixture.playing);
  CHECK(fixture.engine.paused());

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("inState combines with whilePaused") {
  Fixture fixture;

  fixture.engine.addSystem<&recordProbeName>(Update{}, "pausedMenu").whilePaused().inStates({fixture.menu});
  fixture.start();
  fixture.enter(fixture.menu);

  fixture.step();

  CHECK(fixture.probe.log.count("pausedMenu") == 0);

  fixture.engine.pause();
  fixture.step();

  CHECK(fixture.probe.log.count("pausedMenu") == 1);

  fixture.engine.requestState(fixture.playing);
  fixture.step();

  CHECK(fixture.probe.log.count("pausedMenu") == 2);

  fixture.step();

  CHECK(fixture.probe.log.count("pausedMenu") == 2);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("inState applies in the extraction phase") {
  Fixture fixture;

  fixture.engine.addSystem<&recordProbeName>(Extract{}, "menuExtract").inStates({fixture.menu});
  fixture.engine.addSystem<&recordProbeName>(Extract{}, "playingExtract").after("menuExtract").inStates({fixture.playing});
  fixture.engine.requestState(fixture.menu);
  fixture.start();

  fixture.step();

  CHECK(fixture.probe.log.count("menuExtract") == 2);
  CHECK(fixture.probe.log.count("playingExtract") == 0);

  CHECK_INVARIANTS(fixture.world);
}

struct RenderSeen {
  int extractedInMenu = 0;
  int renderedInMenu = 0;
};

void countExtractInMenu(oly::app::FrameRes<RenderSeen> seen) {
  ++seen->extractedInMenu;
}

void countRenderInMenu(oly::app::FrameRes<RenderSeen> seen) {
  ++seen->renderedInMenu;
}

void closeMenuOnSecondStep(Res<Probe> probe, StateRequest<machines::Game> stateRequest) {
  probe->log.calls.push_back("step");

  if (probe->log.calls.size() == 2) {
    stateRequest.request(machines::playing);
  }
}

TEST_CASE("a render phase sees the state conditions of the synchronization point") {
  Fixture fixture;
  RenderSeen& seen = fixture.engine.insertFrameResource(RenderSeen{});

  fixture.engine.addSystem<&closeMenuOnSecondStep>(Update{}, "closeMenu");
  fixture.engine.addSystem<&countExtractInMenu>(Extract{}, "extractInMenu").inStates({fixture.menu});
  fixture.engine.addSystem<&countRenderInMenu>(Render{}, "renderInMenu").inStates({fixture.menu});
  fixture.engine.requestState(fixture.menu);
  fixture.start();

  for (int frameIndex = 0; frameIndex < 5; ++frameIndex) {
    fixture.step();
  }

  CHECK(seen.extractedInMenu > 0);
  CHECK(seen.extractedInMenu < 6);
  CHECK(seen.renderedInMenu == seen.extractedInMenu);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("empty list removes the restriction") {
  Fixture fixture;
  auto registration = fixture.engine.addSystem<&recordProbeName>(Update{}, "free");

  registration.inStates({fixture.menu});
  registration.inStates({});
  fixture.start();

  fixture.step();

  CHECK(fixture.probe.log.count("free") == 1);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("handler with inState: checks the state in each round, and in the dispatch of item 6 the new one applies") {
  Fixture fixture;
  Log inPlayingLog;
  Log inMenuLog;

  fixture.engine.declareEvent<Ping>("Ping");

  const auto inPlaying = fixture.engine.on<Ping>("inPlaying", recordHandlerTime, &inPlayingLog);
  const auto inMenu = fixture.engine.on<Ping>("inMenu", recordHandlerTime, &inMenuLog);

  fixture.engine.setHandlerStates(inPlaying, {fixture.playing});
  fixture.engine.setHandlerStates(inMenu, {fixture.menu});
  fixture.engine.onEnter(fixture.playing, "emit", emitPingHook);
  fixture.engine.requestState(fixture.playing);
  fixture.start();

  fixture.step();

  CHECK(inPlayingLog.times == std::vector<double>{0.0});
  CHECK(inMenuLog.times.empty());

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("event emitted in a hook is dispatched in the same step and counts toward the round limit") {
  Fixture fixture(EngineConfig{.maxEventRounds = 2});

  fixture.engine.declareEvent<Ping>("Ping");
  fixture.engine.on<Ping>("counter", countPings, &fixture.probe.log);
  fixture.engine.addSystem<&emitPingSystem>(Update{}, "emitter");
  fixture.engine.onEnter(fixture.playing, "emit", emitPingHook);
  fixture.engine.requestState(fixture.playing);
  fixture.start();

  fixture.step();

  CHECK(fixture.probe.log.count("handler") == 2);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("request with the hidden tab waits for the first step after returning") {
  Fixture fixture;

  fixture.start();
  fixture.engine.setHidden(true);
  fixture.engine.requestState(fixture.playing);

  fixture.engine.frame(1.0);
  fixture.engine.frame(2.0);
  fixture.engine.setHidden(false);
  fixture.engine.frame(3.0);

  CHECK(fixture.engine.state(machines::game) == fixture.menu);

  fixture.engine.frame(3.0 + 1.0 / 60);

  CHECK(fixture.engine.state(machines::game) == fixture.playing);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("requestState and state through StateRequest and StepInfo") {
  Fixture fixture;

  fixture.probe.next = fixture.playing;
  fixture.engine.addSystem<&seeAndRequestSystem>(Update{}, "requester");
  fixture.start();

  fixture.step();

  CHECK(fixture.probe.seen.front() == fixture.menu);
  CHECK(fixture.engine.state(machines::game) == fixture.playing);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("requestState and state through the handler context") {
  Fixture fixture;

  fixture.probe.next = fixture.playing;
  fixture.engine.declareEvent<Ping>("Ping");
  fixture.engine.on<Ping>("requester", seeAndRequest<HandlerContext>, &fixture.probe);
  fixture.start();
  fixture.engine.emit(Ping{1});

  fixture.step();

  CHECK(fixture.probe.seen == std::vector<State>{fixture.menu});
  CHECK(fixture.engine.state(machines::game) == fixture.playing);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("requestState and state through the task context") {
  Fixture fixture;
  Probe* probe = &fixture.probe;

  probe->next = fixture.playing;
  fixture.start();
  fixture.engine.schedule().after(0.0, seeAndRequestTask, probe);

  fixture.step();

  CHECK(fixture.probe.seen == std::vector<State>{fixture.menu});
  CHECK(fixture.engine.state(machines::game) == fixture.playing);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("requestState and state through the hook context") {
  Fixture fixture;

  fixture.probe.next = fixture.playing;
  fixture.engine.onEnter(fixture.menu, "requester", seeAndRequest<StateContext>, &fixture.probe);

  fixture.start();

  CHECK(fixture.probe.seen == std::vector<State>{fixture.menu});

  fixture.step();

  CHECK(fixture.engine.state(machines::game) == fixture.playing);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("OLY_STATE_HOOK registers by name") {
  CHECK(oly::app::findNamedStateHook("namedEnter") == &namedEnter);
  CHECK(oly::app::findNamedStateHook("none") == nullptr);
}

TEST_CASE("inState with the state at index 31 uses the highest bit of the mask") {
  oly::ecs::World world;
  Engine engine(world);
  Log& log = world.insertResource(Log());

  engine.declareMachine(machines::many);

  const State last = machines::manyState(oly::app::MaxStatesPerMachine - 1);

  engine.addSystem<&recordName>(Update{}, "lastOnly").inStates({last});
  engine.frame(0.0);

  engine.requestState(machines::manyState(0));
  engine.frame(1.0 / 60);
  engine.frame(2.0 / 60);

  CHECK(log.count("lastOnly") == 0);

  engine.requestState(last);
  engine.frame(3.0 / 60);
  engine.frame(4.0 / 60);

  CHECK(last.index == 31);
  CHECK(log.count("lastOnly") == 1);

  CHECK_INVARIANTS(world);
}
