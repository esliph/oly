#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

#include "machines.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/handler.hpp"

using oly::app::Engine;
using oly::app::EngineConfig;
using oly::app::Events;
using oly::app::HandlerContext;
using oly::app::Query;
using oly::app::Render;
using oly::app::Res;
using oly::app::StateRequest;
using oly::app::StepInfo;
using oly::app::Update;
using oly::app::UpdateBefore;
using oly::input::ActionMap;
using oly::input::ButtonAction;
using oly::input::Key;

namespace {

  struct Body {
    float x;
    float velocity;
  };

  struct Fire {
    ButtonAction action;
  };

  struct Ping {
    int value;
  };

  struct Counts {
    int steps = 0;
    int handled = 0;
    int stepsAfterFailure = 0;
  };

  struct Pong {
    int value;
  };

  struct Observed {
    std::vector<bool> sawRender;
  };

  struct Tally {
    int value;
  };

  struct Interpolations {
    std::vector<float> seen;
  };

  std::atomic<bool> g_renderRan{false};
  std::atomic<bool> g_stepFinished{false};

  void react(Query<Body> bodies, Res<const Fire> fire, Res<const ActionMap> actions) {
    if (actions->button(fire->action).pressed) {
      bodies.each([](Body& body) { body.velocity += 1.0f; });
    }
  }

  void integrate(Query<Body> bodies, const StepInfo& step) {
    bodies.each([&](Body& body) { body.x += body.velocity * step.fixedDeltaTime; });
  }

  uint64_t hashOf(oly::ecs::World& world, const std::vector<oly::ecs::Entity>& entities) {
    uint64_t hash = 1469598103934665603ull;

    for (const oly::ecs::Entity entity : entities) {
      const Body& body = world.get<Body>(entity);

      uint32_t bits[2];
      std::memcpy(&bits[0], &body.x, sizeof(float));
      std::memcpy(&bits[1], &body.velocity, sizeof(float));

      for (const uint32_t word : bits) {
        hash = (hash ^ word) * 1099511628211ull;
      }
    }

    return hash;
  }

  std::vector<uint64_t> traceOf(bool pipelined, uint32_t threads) {
    oly::ecs::World world;

    EngineConfig config;
    config.pipelined = pipelined;
    config.threadCount = threads;

    Engine engine(world, config);
    const ButtonAction fire = engine.actions().declareButton("fire");

    engine.actions().bind(fire, Key::Space);
    world.insertResource(Fire{fire});
    engine.addSystem<&react>(UpdateBefore{}, "react");
    engine.addSystem<&integrate>(Update{}, "integrate");

    std::vector<oly::ecs::Entity> entities;

    for (int index = 0; index < 64; ++index) {
      entities.push_back(world.spawn(Body{static_cast<float>(index), 0.25f * static_cast<float>(index % 5)}));
    }

    const double deltas[] = {1.0 / 60, 1.0 / 30, 0.001};
    std::vector<uint64_t> trace;
    double now = 0.0;

    for (int frameIndex = 0; frameIndex < 200; ++frameIndex) {
      if (frameIndex == 10 || frameIndex == 50) {
        engine.hostInput().buttonDown(Key::Space);
      }

      if (frameIndex == 12 || frameIndex == 52) {
        engine.hostInput().buttonUp(Key::Space);
      }

      now += deltas[frameIndex % 3];
      engine.frame(now);
      engine.waitForSimulation();
      trace.push_back(hashOf(world, entities));
    }

    return trace;
  }

  void waitForRender(Res<Observed> observed) {
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(2);

    while (!g_renderRan.load() && std::chrono::steady_clock::now() < limit) {
      std::this_thread::yield();
    }

    observed->sawRender.push_back(g_renderRan.load());
  }

  void signalRender(const StepInfo&) {
    g_renderRan.store(true);
  }

  void throwOnThirdStep(Res<Counts> counts) {
    ++counts->steps;

    if (counts->steps == 3) {
      throw std::runtime_error("step");
    }

    if (counts->steps > 3) {
      ++counts->stepsAfterFailure;
    }
  }

  void sleepThenFinish() {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    g_stepFinished.store(true);
  }

  void emitPing(Events<Ping> pings) {
    pings.emit(Ping{1});
  }

  void requestStateFromSystem(StateRequest<machines::Game> request) {
    request.request(oly::app::State{machines::game.id, 1});
  }

  void idleSystemA() {}

  void idleSystemB() {}

  void idleSystemC() {}

  void idleSystemD() {}

  void sleepOneMillisecond() {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }

  void sleepTwentyMilliseconds() {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }

  void idleHandler(HandlerContext&) {}

  void idleHook(oly::app::StateContext&) {}

  void recordInterpolation(Res<Interpolations> interpolations, const StepInfo& step) {
    interpolations->seen.push_back(step.interpolation);
  }

  std::vector<float> interpolationsOf(bool pipelined) {
    oly::ecs::World world;

    EngineConfig config;
    config.pipelined = pipelined;

    Engine engine(world, config);
    Interpolations& interpolations = world.insertResource(Interpolations{});

    engine.addSystem<&recordInterpolation>(Update{}, "record");

    const double deltas[] = {1.5 / 60, 0.004, 1.0 / 30 + 0.003};
    double now = 0.0;

    for (int frameIndex = 0; frameIndex < 60; ++frameIndex) {
      now += deltas[frameIndex % 3];
      engine.frame(now);
    }

    engine.waitForSimulation();

    return interpolations.seen;
  }

  void callEngineFromHandler(HandlerContext& context) {
    Engine& engine = *static_cast<Engine*>(context.userData());

    ++engine.world().tryResource<Counts>()->handled;
    engine.requestState(oly::app::State{machines::game.id, 1});

    [[maybe_unused]] const double time = engine.time();
    [[maybe_unused]] const bool paused = engine.paused();
  }

}

TEST_CASE("the pipeline gives the same World as the sequential mode") {
  const std::vector<uint64_t> sequential = traceOf(false, 1);

  CHECK(traceOf(true, 1) == sequential);
  CHECK(traceOf(false, 4) == sequential);
  CHECK(traceOf(true, 4) == sequential);
}

TEST_CASE("render runs while the steps run") {
  oly::ecs::World world;

  EngineConfig config;
  config.pipelined = true;

  Engine engine(world, config);
  Observed& observed = world.insertResource(Observed{});

  engine.addSystem<&waitForRender>(Update{}, "waitForRender");
  engine.addSystem<&signalRender>(Render{}, "signalRender");

  double now = 0.0;

  for (int frameIndex = 0; frameIndex < 8; ++frameIndex) {
    g_renderRan.store(false);
    now += 1.0 / 60;
    engine.frame(now);
    engine.waitForSimulation();
  }

  REQUIRE(observed.sawRender.size() >= 5);

  for (size_t index = 2; index < observed.sawRender.size(); ++index) {
    CHECK(observed.sawRender[index]);
  }
}

TEST_CASE("an exception on the simulation thread reaches the next frame, and the one after recovers") {
  oly::ecs::World world;

  EngineConfig config;
  config.pipelined = true;

  Engine engine(world, config);
  Counts& counts = world.insertResource(Counts{});

  engine.addSystem<&throwOnThirdStep>(Update{}, "throwOnThirdStep");

  double now = 0.0;

  for (int frameIndex = 0; frameIndex < 4; ++frameIndex) {
    now += 1.0 / 60;
    engine.frame(now);
  }

  now += 1.0 / 60;
  CHECK_THROWS_AS(engine.frame(now), std::runtime_error);

  now += 1.0 / 60;
  CHECK_NOTHROW(engine.frame(now));

  for (int frameIndex = 0; frameIndex < 4; ++frameIndex) {
    now += 1.0 / 60;
    engine.frame(now);
  }

  engine.waitForSimulation();

  CHECK(counts.stepsAfterFailure > 0);
}

TEST_CASE("the Engine destroyed while steps run joins them") {
  oly::ecs::World world;

  EngineConfig config;
  config.pipelined = true;

  g_stepFinished.store(false);

  auto engine = std::make_unique<Engine>(world, config);

  engine->addSystem<&sleepThenFinish>(Update{}, "sleep");

  engine->frame(0.0);
  engine->frame(1.0 / 60);
  engine.reset();

  CHECK(g_stepFinished.load());
}

TEST_CASE("engine calls from inside a step do not wait for themselves") {
  oly::ecs::World world;

  EngineConfig config;
  config.pipelined = true;

  Engine engine(world, config);
  Counts& counts = world.insertResource(Counts{});

  engine.declareMachine(machines::game);
  engine.declareEvent<Ping>();
  engine.addSystem<&emitPing>(Update{}, "emitPing");
  engine.on<Ping>("callEngine", callEngineFromHandler, &engine);

  double now = 0.0;

  for (int frameIndex = 0; frameIndex < 6; ++frameIndex) {
    now += 1.0 / 60;
    engine.frame(now);
  }

  engine.waitForSimulation();

  CHECK(counts.handled > 0);
}

// A frame renders after the simulation thread started the steps it launched, so the two intervals intersect whenever the steps outlast
// the render: waking a thread takes an unbounded time, and without the wait a short render could end before the steps began.
TEST_CASE("the render of a frame starts after the steps it launched began") {
  oly::ecs::World world;

  EngineConfig config;
  config.pipelined = true;

  Engine engine(world, config);

  engine.addSystem<&idleSystemA>(Update{}, "idle");
  engine.setTimingEnabled(true);

  double now = 0.0;

  engine.frame(now);

  uint64_t previousRenderStart = 0;
  int checked = 0;

  for (int frameIndex = 0; frameIndex < 300; ++frameIndex) {
    now += 1.0 / 60;
    engine.frame(now);

    const oly::app::FrameTiming timing = engine.frameTiming();

    if (timing.steps > 0 && previousRenderStart > 0) {
      CHECK(timing.stepsStartNanoseconds <= previousRenderStart);

      ++checked;
    }

    previousRenderStart = timing.renderStartNanoseconds;
  }

  engine.waitForSimulation();

  CHECK(checked > 200);
}

// A system may run on a pool worker, which is not the simulation thread: waiting for the simulation there waits for the job it runs in.
TEST_CASE("engine calls from a system on a pool worker do not wait for the simulation") {
  oly::ecs::World world;

  EngineConfig config;
  config.pipelined = true;
  config.threadCount = 4;

  Engine engine(world, config);

  engine.declareMachine(machines::game);
  engine.addSystem<&idleSystemA>(Update{}, "idleA");
  engine.addSystem<&idleSystemB>(Update{}, "idleB");
  engine.addSystem<&idleSystemC>(Update{}, "idleC");
  engine.addSystem<&idleSystemD>(Update{}, "idleD");
  engine.addSystem<&requestStateFromSystem>(Update{}, "requestState");

  double now = 0.0;

  for (int frameIndex = 0; frameIndex < 200; ++frameIndex) {
    now += 1.0 / 60;
    engine.frame(now);
  }

  engine.waitForSimulation();

  CHECK(engine.time() > 0.0);
}

TEST_CASE("setHidden while steps run waits, then releases the buttons") {
  oly::ecs::World world;

  EngineConfig config;
  config.pipelined = true;

  Engine engine(world, config);
  const ButtonAction fire = engine.actions().declareButton("fire");

  engine.actions().bind(fire, Key::Space);
  g_stepFinished.store(false);
  engine.addSystem<&sleepThenFinish>(Update{}, "sleep");

  engine.frame(0.0);
  engine.hostInput().buttonDown(Key::Space);
  engine.frame(1.0 / 60);
  g_stepFinished.store(false);
  engine.frame(2.0 / 60);
  engine.setHidden(true);

  CHECK(g_stepFinished.load());

  engine.actions().capture();

  CHECK_FALSE(engine.actions().button(fire).held);
}

TEST_CASE("calls between frames that change the simulation wait for the launched steps") {
  oly::ecs::World world;

  EngineConfig config;
  config.pipelined = true;

  Engine engine(world, config);

  engine.declareMachine(machines::game);
  engine.declareEvent<Ping>();

  const oly::app::HandlerId handler = engine.on<Ping>("idle", idleHandler);
  const oly::app::SystemId sleeper = engine.addSystem<&sleepThenFinish>(Update{}, "sleep").id();

  engine.frame(0.0);
  g_stepFinished.store(false);
  engine.frame(1.0 / 60);

  SUBCASE("setWhilePaused") {
    engine.setWhilePaused(sleeper, true);
  }

  SUBCASE("declareAction") {
    engine.declareAction(oly::input::buttonAction("pipeline_test::late").id);
  }

  SUBCASE("declareEvent") {
    engine.declareEvent<Pong>();
  }

  SUBCASE("on") {
    engine.on<Ping>("late", idleHandler);
  }

  SUBCASE("setSystemStates") {
    engine.setSystemStates(sleeper, {machines::menu});
  }

  SUBCASE("setHandlerStates") {
    engine.setHandlerStates(handler, {machines::menu});
  }

  SUBCASE("onEnter") {
    engine.onEnter(machines::playing, "late", idleHook);
  }

  CHECK(g_stepFinished.load());
}

TEST_CASE("a frame resource inserted while the steps run is found") {
  oly::ecs::World world;

  EngineConfig config;
  config.pipelined = true;

  Engine engine(world, config);

  engine.addSystem<&sleepThenFinish>(Update{}, "sleep");
  engine.frame(0.0);
  engine.frame(1.0 / 60);

  engine.insertFrameResource(Tally{3});

  CHECK(engine.frameResource<Tally>().value == 3);
}

TEST_CASE("a fixed step sees the same interpolation with the pipeline on and off") {
  const std::vector<float> sequential = interpolationsOf(false);

  const std::vector<float> pipelined = interpolationsOf(true);

  CHECK(pipelined == sequential);
}

TEST_CASE("the timings read between frames are the steps the previous frame launched") {
  oly::ecs::World world;

  EngineConfig config;
  config.pipelined = true;

  Engine engine(world, config);

  world.insertResource(Fire{engine.actions().declareButton("fire")});
  engine.addSystem<&integrate>(Update{}, "integrate");
  world.spawn(Body{0.0f, 1.0f});
  engine.setTimingEnabled(true);

  engine.frame(0.0);
  engine.frame(2.0 / 60 + 0.001);

  CHECK(engine.frameTiming().steps == 0);

  engine.frame(3.0 / 60 + 0.001);

  CHECK(engine.frameTiming().steps == 2);
  CHECK(engine.frameTiming().stepsEndNanoseconds >= engine.frameTiming().stepsStartNanoseconds);
  CHECK(engine.frameTiming().renderEndNanoseconds >= engine.frameTiming().renderStartNanoseconds);

  bool ran = false;

  for (const oly::app::SystemTiming& timing : engine.systemTimings()) {
    if (timing.name == "integrate") {
      ran = timing.ran;
    }
  }

  CHECK(ran);
}

TEST_CASE("a pipelined frame records the steps it joined") {
  for (const uint32_t threadCount : {1u, 4u}) {
    CAPTURE(threadCount);

    oly::ecs::World world;

    EngineConfig config;
    config.pipelined = true;
    config.threadCount = threadCount;

    Engine engine(world, config);

    engine.addSystem<&idleSystemA>(Update{}, "idleA");
    engine.addSystem<&idleSystemB>(Update{}, "idleB");
    engine.setTimingEnabled(true);
    engine.frame(0.0);
    engine.frame(3.0 / 60);

    engine.frame(3.0 / 60);

    const oly::app::FrameRecord& record = engine.lastFrameRecord();

    REQUIRE(record.steps().size() == 3);
    CHECK(record.frame().steps == 3);

    for (uint32_t step = 0; step < 3; ++step) {
      for (const oly::app::SystemTiming& timing : record.stepSystems(step)) {
        CHECK(timing.ran);
        CHECK(timing.thread < threadCount);
      }
    }
  }
}

TEST_CASE("steps launched with the timing off are not counted when it turns on") {
  oly::ecs::World world;

  EngineConfig config;
  config.pipelined = true;

  Engine engine(world, config);

  engine.addSystem<&idleSystemA>(Update{}, "idle");
  engine.frame(0.0);
  engine.frame(3.0 / 60);
  engine.setTimingEnabled(true);

  engine.frame(3.0 / 60);

  CHECK(engine.lastFrameRecord().steps().size() == 0);
  CHECK(engine.frameTiming().steps == 0);
  CHECK(engine.frameTiming().stepsStartNanoseconds == 0);
  CHECK(engine.frameTiming().stepsEndNanoseconds == 0);
}

TEST_CASE("no step is recorded twice or lost") {
  for (const uint32_t threadCount : {1u, 4u}) {
    CAPTURE(threadCount);

    oly::ecs::World world;

    EngineConfig config;
    config.pipelined = true;
    config.threadCount = threadCount;

    Engine engine(world, config);

    engine.addSystem<&idleSystemA>(Update{}, "idle");
    engine.setTimingEnabled(true);

    const double deltas[] = {1.5 / 60, 0.004, 1.0 / 30 + 0.003, 0.0, 0.06};
    double now = 0.0;
    size_t recorded = 0;

    for (int frameIndex = 0; frameIndex < 30; ++frameIndex) {
      now += deltas[frameIndex % 5];
      engine.frame(now);
      recorded += engine.lastFrameRecord().steps().size();
    }

    engine.waitForSimulation();
    engine.frame(now);
    recorded += engine.lastFrameRecord().steps().size();

    const auto ran = static_cast<size_t>(std::lround(engine.time() / engine.fixedDeltaTime()));

    CHECK(ran > 0);
    CHECK(recorded == ran);
  }
}

TEST_CASE("the steps run beside the previous frame's render") {
  for (const uint32_t threadCount : {1u, 4u}) {
    CAPTURE(threadCount);

    oly::ecs::World world;

    EngineConfig config;
    config.pipelined = true;
    config.threadCount = threadCount;

    Engine engine(world, config);

    engine.addSystem<&sleepOneMillisecond>(Update{}, "step");
    engine.addSystem<&sleepTwentyMilliseconds>(Render{}, "draw");
    engine.setTimingEnabled(true);
    engine.frame(0.0);
    engine.frame(1.0 / 60);

    const uint64_t previousRenderEnd = engine.lastFrameRecord().frame().renderEndNanoseconds;

    engine.frame(1.0 / 60);

    const oly::app::FrameRecord& record = engine.lastFrameRecord();

    REQUIRE(record.steps().size() == 1);
    CHECK(record.steps()[0].startNanoseconds < previousRenderEnd);
  }
}
