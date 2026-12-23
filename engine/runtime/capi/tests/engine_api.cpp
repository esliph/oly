#include "oly/capi/engine_api.h"

#include <doctest/doctest.h>

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/handler.hpp"
#include "oly/app/plugin.hpp"
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/app/task_context.hpp"
#include "oly/capi/c_api.h"
#include "oly/capi/engine.hpp"
#include "oly/capi/world.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "test_actions.hpp"
#include "test_events.hpp"
#include "test_machines.hpp"

namespace {

  std::vector<std::string> g_order;
  std::vector<std::pair<OlyEngine*, uint32_t>> g_invocations;
  std::vector<uint32_t> g_kinds;
  std::vector<uint32_t> g_eventCounts;
  std::vector<uint32_t> g_values;
  std::vector<void*> g_userData;
  std::vector<void*> g_secondUserData;
  void (*g_action)(OlyEngine*, uint32_t) = nullptr;
  uint32_t g_actionKind = OLY_SCRIPT_SYSTEM;
  OlyEntity g_created{};
  OlyEntity g_createdByHandler{};
  int g_actionCalls = 0;

  void recordingInvoker(void* userData, OlyEngine* engine, uint32_t kind, uint32_t id, const void* events, uint32_t eventCount) {
    g_order.push_back("s");
    g_userData.push_back(userData);
    g_invocations.emplace_back(engine, id);
    g_kinds.push_back(kind);
    g_eventCounts.push_back(eventCount);

    const auto* batch = static_cast<const CapiTestEvent*>(events);

    for (uint32_t index = 0; batch != nullptr && index < eventCount; ++index) {
      g_values.push_back(batch[index].value);
    }

    if (g_action && kind == g_actionKind) {
      g_action(engine, id);
    }
  }

  void secondInvoker(void* userData, OlyEngine*, uint32_t, uint32_t, const void*, uint32_t) {
    g_secondUserData.push_back(userData);
  }

  void nativeTask(oly::app::TaskContext&) {
    g_order.push_back("n");
  }

  uint32_t discardsOf(uint32_t scriptId) {
    uint32_t count = 0;

    for (size_t index = 0; index < g_kinds.size(); ++index) {
      if (g_kinds[index] == OLY_SCRIPT_TASK_DISCARD && g_invocations[index].second == scriptId) {
        ++count;
      }
    }

    return count;
  }

  struct EngineFixture {
    OlyEngine* engine;
    double now = 0.0;
    bool primed = false;

    explicit EngineFixture(uint32_t threadCount = 1, uint32_t archetypeIdleCollections = 60, int32_t pipelined = 0)
      : engine(olyEngineCreate(60.0, 5, 16, threadCount, archetypeIdleCollections, pipelined)) {
      g_order.clear();
      g_invocations.clear();
      g_kinds.clear();
      g_eventCounts.clear();
      g_values.clear();
      g_userData.clear();
      g_secondUserData.clear();
      g_action = nullptr;
      g_actionKind = OLY_SCRIPT_SYSTEM;
      g_created = OlyEntity{};
      g_createdByHandler = OlyEntity{};
      g_actionCalls = 0;
      olyEngineSetScriptInvoker(engine, &recordingInvoker, this);
    }

    ~EngineFixture() {
      olyEngineDestroy(engine);
    }

    void step() {
      olyEngineFrame(engine, 0.0);
      olyEngineFrame(engine, 1.0 / 60);
    }

    // One step per call, in sequence (step only suits single-step tests).
    void next() {
      if (!primed) {
        olyEngineFrame(engine, 0.0);
        primed = true;
      }

      now += 1.0 / 60;
      olyEngineFrame(engine, now);
    }

    bool invariantsHold() {
      char message[256];
      const bool ok = olyWorldCheckInvariants(olyEngineWorld(engine), message, sizeof(message)) == 1;

      CHECK_MESSAGE(ok, message);

      return ok;
    }
  };

  void spawnWithA(OlyEngine* engine, uint32_t) {
    OlyEntity entity{};

    olySystemSpawn(engine, &entity);

    A value{7};

    olySystemAdd(engine, entity.index, entity.generation, oly::ecs::componentId<A>(), &value);
  }

  void emitValue(OlyEngine* engine, uint32_t value) {
    const CapiTestEvent event{value, 0.0f};

    olyEngineEmit(engine, 0, &event);
  }

  void emitTwoFromScript(OlyEngine* engine, uint32_t) {
    emitValue(engine, 5);
  }

  // Scans only the first indices and generations: enough for the few spawns in these tests.
  std::vector<OlyEntity> aliveEntities(OlyWorld* world) {
    std::vector<OlyEntity> alive;

    for (uint32_t index = 0; index < 4; ++index) {
      for (uint32_t generation = 0; generation < 3; ++generation) {
        if (olyEntityIsAlive(world, index, generation) == 1) {
          alive.push_back(OlyEntity{index, generation});
        }
      }
    }

    return alive;
  }

  uint32_t g_spawnerId = 0;
  size_t g_observedAlive = 0;

  void spawnOrObserve(OlyEngine* engine, uint32_t id) {
    if (id == g_spawnerId) {
      spawnWithA(engine, id);
    } else {
      g_observedAlive = aliveEntities(olyEngineWorld(engine)).size();
    }
  }

  constexpr uint32_t SpaceUsage = 0x0007'002Cu;
  constexpr uint32_t KeyWUsage = 0x0007'001Au;
  constexpr uint32_t KeySUsage = 0x0007'0016u;
  constexpr uint32_t KeyAUsage = 0x0007'0004u;
  constexpr uint32_t KeyDUsage = 0x0007'0007u;

  bool g_sawJumpPressed = false;

  struct ActionFixture : EngineFixture {
    double now = 0.0;
    bool started = false;

    void stepOnce() {
      if (!started) {
        olyEngineFrame(engine, now);
        started = true;
      }

      now += 1.0 / 60;
      olyEngineFrame(engine, now);
    }
  };

  constexpr uint32_t MenuState = 0;
  constexpr uint32_t PlayingState = 1;

  uint32_t countKind(uint32_t kind) {
    uint32_t count = 0;

    for (const uint32_t recorded : g_kinds) {
      count += recorded == kind ? 1 : 0;
    }

    return count;
  }

  void spawnOnce(OlyEngine* engine, uint32_t) {
    if (olyEngineState(engine, capiGame().id) != MenuState || g_actionCalls > 0) {
      return;
    }

    ++g_actionCalls;
    olyDirectSpawn(engine, &g_created);
  }

  void spawnAndScopeOnce(OlyEngine* engine, uint32_t) {
    if (olyEngineState(engine, capiGame().id) != MenuState || g_actionCalls > 0) {
      return;
    }

    ++g_actionCalls;

    if (g_actionKind == OLY_SCRIPT_SYSTEM) {
      olySystemSpawn(engine, &g_created);
      olyContextScopeTo(engine, g_created.index, g_created.generation, capiGame().id);
    } else {
      olyDirectSpawn(engine, &g_createdByHandler);
      olyContextScopeTo(engine, g_createdByHandler.index, g_createdByHandler.generation, capiGame().id);
    }
  }

  void recordPluginSystem() {
    g_order.push_back("p");
  }

  // A plugin's system reaches a client by its name only: no olyEngineAdd* call returned its id.
  struct RecordingPlugin : oly::app::Plugin {
    void install(oly::app::Engine& engine) override {
      engine.addSystem<&recordPluginSystem>(oly::app::Update{}, "recording.record");
    }
  };

#if !defined(__EMSCRIPTEN__)
  uint32_t aliveFirstEntities(OlyWorld* world) {
    uint32_t alive = 0;

    for (uint32_t index = 0; index < 16; ++index) {
      alive += static_cast<uint32_t>(olyEntityIsAlive(world, index, 0) == 1);
    }

    return alive;
  }

  uint32_t spawnedAfterFrames(int32_t pipelined) {
    EngineFixture fixture(1, 60, pipelined);

    olyEngineAddScriptSystem(fixture.engine, 1, "spawner");
    g_action = spawnWithA;

    for (int frameIndex = 0; frameIndex < 10; ++frameIndex) {
      fixture.next();
    }

    olyEngineWaitForSimulation(fixture.engine);

    return aliveFirstEntities(olyEngineWorld(fixture.engine));
  }
#endif

}

void capiTestNative() {
  g_order.push_back("n");
}

OLY_SYSTEM(capiTestNative);

void capiTestAlpha() {
  g_order.push_back("a");
}

OLY_SYSTEM(capiTestAlpha);

void capiTestBeta() {
  g_order.push_back("b");
}

OLY_SYSTEM(capiTestBeta);

OLY_HANDLER(capiTestNativeHandler, CapiTestEvent) {
  g_order.push_back("n");

  for (const CapiTestEvent& event : events) {
    g_values.push_back(event.value);
  }
}

OLY_HANDLER(capiTestOtherHandler, CapiOtherEvent) {}

TEST_CASE("script system is called by the invoker, in order with the native ones") {
  EngineFixture fixture;
  const uint32_t first = olyEngineAddScriptSystem(fixture.engine, 1, "s1");
  const uint32_t native = olyEngineAddNativeSystem(fixture.engine, 1, "capiTestNative");
  const uint32_t second = olyEngineAddScriptSystem(fixture.engine, 1, "s2");

  olyEngineOrderSystems(fixture.engine, first, native);
  olyEngineOrderSystems(fixture.engine, native, second);

  fixture.step();

  CHECK(native != OLY_INVALID_SYSTEM);

  CHECK(g_order == std::vector<std::string>{"s", "n", "s"});

  REQUIRE(g_invocations.size() == 2);
  CHECK(g_invocations[0].first == fixture.engine);
  CHECK(g_invocations[0].second == first);
  CHECK(g_invocations[1].second == second);
  CHECK(fixture.invariantsHold());
}

TEST_CASE("a system registered at phase 4 is the rebuild and runs once") {
  EngineFixture fixture;
  const uint32_t rebuild = olyEngineAddScriptSystem(fixture.engine, 4, "rebuild");

  fixture.next();
  fixture.next();
  fixture.next();

  REQUIRE(g_invocations.size() == 1);
  CHECK(g_invocations[0].second == rebuild);
  CHECK(fixture.invariantsHold());
}

TEST_CASE("olyEngineOrderSystems orders two native systems of one phase") {
  EngineFixture fixture;
  const uint32_t alpha = olyEngineAddNativeSystem(fixture.engine, 1, "capiTestAlpha");
  const uint32_t beta = olyEngineAddNativeSystem(fixture.engine, 1, "capiTestBeta");

  olyEngineOrderSystems(fixture.engine, beta, alpha);

  fixture.step();

  CHECK(g_order == std::vector<std::string>{"b", "a"});
  CHECK(fixture.invariantsHold());
}

TEST_CASE("a script system is ordered against a native one") {
  EngineFixture fixture;
  const uint32_t native = olyEngineAddNativeSystem(fixture.engine, 1, "capiTestNative");
  const uint32_t script = olyEngineAddScriptSystem(fixture.engine, 1, "s");

  olyEngineOrderSystems(fixture.engine, script, native);

  fixture.step();

  CHECK(g_order == std::vector<std::string>{"s", "n"});
  CHECK(fixture.invariantsHold());
}

TEST_CASE("olyEngineOrderSystemByName orders script systems around a plugin's system") {
  EngineFixture fixture;

  oly::capi::engineOf(fixture.engine).installPlugin<RecordingPlugin>();

  const uint32_t last = olyEngineAddScriptSystem(fixture.engine, 1, "a.last");
  const uint32_t first = olyEngineAddScriptSystem(fixture.engine, 1, "z.first");

  olyEngineOrderSystemByName(fixture.engine, last, 0, "recording.record");
  olyEngineOrderSystemByName(fixture.engine, first, 1, "recording.record");

  fixture.step();

  CHECK(g_order == std::vector<std::string>{"s", "p", "s"});

  REQUIRE(g_invocations.size() == 2);
  CHECK(g_invocations[0].second == first);
  CHECK(g_invocations[1].second == last);
  CHECK(fixture.invariantsHold());
}

TEST_CASE("olyEngineOrderSystemByName copies the name, of a system registered later") {
  EngineFixture fixture;
  const uint32_t script = olyEngineAddScriptSystem(fixture.engine, 1, "z.script");
  std::string name = "recording.record";

  olyEngineOrderSystemByName(fixture.engine, script, 1, name.c_str());
  name.assign(name.size(), '?');
  oly::capi::engineOf(fixture.engine).installPlugin<RecordingPlugin>();

  fixture.step();

  CHECK(g_order == std::vector<std::string>{"s", "p"});
  CHECK(fixture.invariantsHold());
}

// With asserts on, the first frame stops the process (contract_death). A web build compiles the Engine without exceptions.
#if !OLY_ENABLE_ASSERTS && !defined(__EMSCRIPTEN__)
TEST_CASE("olyEngineOrderSystemByName with a name no system has makes the first frame throw") {
  EngineFixture fixture;
  const uint32_t script = olyEngineAddScriptSystem(fixture.engine, 1, "s");

  olyEngineOrderSystemByName(fixture.engine, script, 1, "typo");

  CHECK_THROWS_WITH_AS(olyEngineFrame(fixture.engine, 0.0), "frame: constraint names system \"typo\", which is not registered", std::runtime_error);
  CHECK(g_order.empty());
}
#endif

TEST_CASE("unknown native name returns OLY_INVALID_SYSTEM") {
  EngineFixture fixture;

  CHECK(olyEngineAddNativeSystem(fixture.engine, 1, "doesNotExist") == OLY_INVALID_SYSTEM);
}

TEST_CASE("olySystemSpawn and olySystemAdd inside the script are applied at the end of the phase") {
  EngineFixture fixture;

  olyEngineAddScriptSystem(fixture.engine, 1, "spawner");
  g_action = spawnWithA;

  fixture.step();

  OlyWorld* world = olyEngineWorld(fixture.engine);
  const std::vector<OlyEntity> alive = aliveEntities(world);

  REQUIRE(alive.size() == 1);

  const A* value = static_cast<const A*>(olyComponentGet(world, alive[0].index, alive[0].generation, oly::ecs::componentId<A>()));

  REQUIRE(value != nullptr);
  CHECK(value->value == 7);
  CHECK(fixture.invariantsHold());
}

TEST_CASE("a script system in Extract reads the World") {
  EngineFixture fixture;

  g_spawnerId = olyEngineAddScriptSystem(fixture.engine, 1, "spawner");
  olyEngineAddScriptSystem(fixture.engine, 5, "observer");
  g_observedAlive = 0;
  g_action = spawnOrObserve;

  fixture.step();

  CHECK(g_observedAlive == 1);
  CHECK(fixture.invariantsHold());
}

#if !defined(__EMSCRIPTEN__)
TEST_CASE("a pipelined engine created through the C API runs and waits") {
  const uint32_t sequential = spawnedAfterFrames(0);

  CHECK(sequential > 0);
  CHECK(spawnedAfterFrames(1) == sequential);
}
#endif

TEST_CASE("two engines in the same process: each calls its own invoker with its own userData") {
  EngineFixture fixture;
  EngineFixture other;

  olyEngineAddScriptSystem(fixture.engine, 1, "first");
  olyEngineAddScriptSystem(other.engine, 1, "second");

  other.step();

  REQUIRE(!g_invocations.empty());

  for (size_t index = 0; index < g_invocations.size(); ++index) {
    CHECK(g_invocations[index].first == other.engine);
    CHECK(g_userData[index] == &other);
  }
}

TEST_CASE("two engines with different invokers: each frame calls only its own engine's invoker") {
  EngineFixture first;
  EngineFixture second;
  int secondData = 0;

  olyEngineSetScriptInvoker(second.engine, &secondInvoker, &secondData);
  olyEngineAddScriptSystem(first.engine, 1, "first");
  olyEngineAddScriptSystem(second.engine, 1, "second");

  first.step();

  const size_t firstCalls = g_userData.size();

  second.step();

  REQUIRE(firstCalls > 0);
  CHECK(g_userData.size() == firstCalls);
  CHECK(g_userData == std::vector<void*>(firstCalls, &first));

  REQUIRE(!g_secondUserData.empty());
  CHECK(g_secondUserData == std::vector<void*>(g_secondUserData.size(), &secondData));
}

TEST_CASE("the invoker installed between frames runs the next script call") {
  EngineFixture fixture;
  int replacement = 0;

  olyEngineAddScriptSystem(fixture.engine, 1, "s");

  fixture.next();

  olyEngineSetScriptInvoker(fixture.engine, &recordingInvoker, &replacement);
  fixture.next();

  CHECK(g_userData == std::vector<void*>{&fixture, &replacement});
}

TEST_CASE("olyEngineWorld works with the existing World API") {
  EngineFixture fixture;
  OlyWorld* world = olyEngineWorld(fixture.engine);
  OlyEntity entity{};

  olyEntitySpawn(world, &entity);

  CHECK(olyEntityIsAlive(world, entity.index, entity.generation) == 1);
}

TEST_CASE("schema events are declared at creation, in order") {
  EngineFixture fixture;

  CHECK(oly::capi::engineOf(fixture.engine).eventTypeOf(oly::app::eventKey<CapiTestEvent>()) == 0);
  CHECK(oly::capi::engineOf(fixture.engine).eventTypeCount() == 1);
}

TEST_CASE("script handler receives kind, id and the batch") {
  EngineFixture fixture;
  const uint32_t handler = olyEngineAddScriptHandler(fixture.engine, 0, "h");

  emitValue(fixture.engine, 1);
  emitValue(fixture.engine, 2);

  fixture.step();

  REQUIRE(g_kinds.size() == 1);
  CHECK(g_kinds[0] == OLY_SCRIPT_HANDLER);
  CHECK(g_invocations[0].second == handler);
  CHECK(g_eventCounts[0] == 2);
  CHECK(g_values == std::vector<uint32_t>{1, 2});
  CHECK(fixture.invariantsHold());
}

TEST_CASE("script handlers and a native one by name in registration order") {
  EngineFixture fixture;

  olyEngineAddScriptHandler(fixture.engine, 0, "s1");

  const uint32_t native = olyEngineAddNativeHandler(fixture.engine, 0, "capiTestNativeHandler");

  olyEngineAddScriptHandler(fixture.engine, 0, "s2");
  emitValue(fixture.engine, 1);

  fixture.step();

  CHECK(native != OLY_INVALID_HANDLER);
  CHECK(native != OLY_HANDLER_TYPE_MISMATCH);

  CHECK(g_order == std::vector<std::string>{"s", "n", "s"});
}

TEST_CASE("script system still receives OLY_SCRIPT_SYSTEM") {
  EngineFixture fixture;

  olyEngineAddScriptSystem(fixture.engine, 1, "s");

  fixture.step();

  REQUIRE(g_kinds.size() == 1);
  CHECK(g_kinds[0] == OLY_SCRIPT_SYSTEM);
  CHECK(g_eventCounts[0] == 0);
}

TEST_CASE("unknown handler name and handler of another type") {
  EngineFixture fixture;

  CHECK(olyEngineAddNativeHandler(fixture.engine, 0, "doesNotExist") == OLY_INVALID_HANDLER);
  CHECK(olyEngineAddNativeHandler(fixture.engine, 0, "capiTestOtherHandler") == OLY_HANDLER_TYPE_MISMATCH);
}

TEST_CASE("olyEngineEmit inside a script system is dispatched in the same step") {
  EngineFixture fixture;

  olyEngineAddScriptSystem(fixture.engine, 1, "emitter");
  olyEngineAddNativeHandler(fixture.engine, 0, "capiTestNativeHandler");
  g_action = emitTwoFromScript;

  fixture.step();

  CHECK(g_values == std::vector<uint32_t>{5});
}

void capiTestReadJump(oly::app::Res<const oly::input::ActionMap> actionMap) {
  g_sawJumpPressed = actionMap->button(capiJump()).pressed;
}

OLY_SYSTEM(capiTestReadJump);

TEST_CASE("schema actions are declared at creation, in order") {
  EngineFixture fixture;
  const oly::input::ActionMap& actions = oly::capi::engineOf(fixture.engine).actions();

  CHECK(actions.actionCount() == 3);
  CHECK(oly::input::actionName(capiJump().id) == "capitest::capiJump");
  CHECK(oly::input::actionKind(capiAim().id) == oly::input::ActionKind::Pointer);
  CHECK(actions.declared(capiMove().id));
}

TEST_CASE("olyEngineCreate declares the schema machines") {
  EngineFixture fixture;

  CHECK(oly::capi::engineOf(fixture.engine).machineCount() == 1);
}

TEST_CASE("bind, press and read through the snapshot") {
  ActionFixture fixture;

  g_sawJumpPressed = false;
  olyEngineAddNativeSystem(fixture.engine, 1, "capiTestReadJump");

  olyEngineBindButton(fixture.engine, capiJump().id, SpaceUsage);
  olyEngineButtonDown(fixture.engine, SpaceUsage);

  fixture.stepOnce();

  CHECK(olyEngineActionSnapshot(fixture.engine)[capiJump().id].flags == (OLY_ACTION_PRESSED | OLY_ACTION_HELD));
  CHECK(g_sawJumpPressed);
}

TEST_CASE("axis and pointer through the C API") {
  ActionFixture fixture;

  olyEngineBindAxis2d(fixture.engine, capiMove().id, KeyWUsage, KeySUsage, KeyAUsage, KeyDUsage);
  olyEngineButtonDown(fixture.engine, KeyDUsage);
  olyEnginePointerMove(fixture.engine, 5.0f, 6.0f);

  fixture.stepOnce();

  const OlyActionState* snapshot = olyEngineActionSnapshot(fixture.engine);

  CHECK(snapshot[capiMove().id].x == 1.0f);
  CHECK(snapshot[capiMove().id].y == 0.0f);

  CHECK(snapshot[capiAim().id].x == 5.0f);
  CHECK(snapshot[capiAim().id].y == 6.0f);
  CHECK(snapshot[capiAim().id].flags == OLY_ACTION_VALID);
}

TEST_CASE("isBound, clearBindings and releaseAll") {
  ActionFixture fixture;

  olyEngineBindButton(fixture.engine, capiJump().id, SpaceUsage);

  CHECK(olyEngineIsBound(fixture.engine, SpaceUsage) == 1);

  olyEngineClearBindings(fixture.engine, capiJump().id);

  CHECK(olyEngineIsBound(fixture.engine, SpaceUsage) == 0);

  olyEngineBindButton(fixture.engine, capiJump().id, SpaceUsage);
  olyEngineButtonDown(fixture.engine, SpaceUsage);
  fixture.stepOnce();

  olyEngineReleaseAll(fixture.engine);
  fixture.stepOnce();

  CHECK((olyEngineActionSnapshot(fixture.engine)[capiJump().id].flags & OLY_ACTION_RELEASED) != 0);
}

TEST_CASE("the snapshot address does not change between frames") {
  ActionFixture fixture;
  const OlyActionState* before = olyEngineActionSnapshot(fixture.engine);

  olyEngineBindButton(fixture.engine, capiJump().id, SpaceUsage);

  for (int step = 0; step < 3; ++step) {
    olyEngineButtonDown(fixture.engine, SpaceUsage);
    fixture.stepOnce();
    olyEngineButtonUp(fixture.engine, SpaceUsage);
  }

  CHECK(olyEngineActionSnapshot(fixture.engine) == before);
}

TEST_CASE("after script task: OLY_SCRIPT_TASK with lastRun 1, no discard") {
  EngineFixture fixture;
  OlyTaskHandle task{};

  olyEngineScheduleScriptTask(fixture.engine, 0.0, 0.0, 42, &task);

  olyEngineFrame(fixture.engine, 0.0);
  olyEngineFrame(fixture.engine, 1.0 / 60);

  CHECK(g_kinds == std::vector<uint32_t>{OLY_SCRIPT_TASK});
  REQUIRE(g_invocations.size() == 1);
  CHECK(g_invocations[0] == std::pair<OlyEngine*, uint32_t>{fixture.engine, 42});
  CHECK(g_eventCounts == std::vector<uint32_t>{1});

  CHECK(olyEngineIsTaskPending(fixture.engine, task.slot, task.generation) == 0);
  CHECK(fixture.invariantsHold());
}

TEST_CASE("every script task: lastRun 0 and cancel discards once") {
  EngineFixture fixture;
  OlyTaskHandle task{};

  olyEngineScheduleScriptTask(fixture.engine, 1.0 / 60, 1.0 / 60, 7, &task);

  for (int step = 0; step <= 3; ++step) {
    olyEngineFrame(fixture.engine, static_cast<double>(step) / 60);
  }

  CHECK(g_eventCounts == std::vector<uint32_t>{0, 0});
  CHECK(olyEngineIsTaskPending(fixture.engine, task.slot, task.generation) == 1);

  CHECK(olyEngineCancelTask(fixture.engine, task.slot, task.generation) == 1);
  CHECK(olyEngineCancelTask(fixture.engine, task.slot, task.generation) == 0);
  CHECK(discardsOf(7) == 1);
  CHECK(fixture.invariantsHold());
}

TEST_CASE("olyEngineDestroy discards the pending script tasks") {
  EngineFixture fixture;
  OlyTaskHandle first{};
  OlyTaskHandle second{};

  olyEngineScheduleScriptTask(fixture.engine, 10.0, 0.0, 1, &first);
  olyEngineScheduleScriptTask(fixture.engine, 1.0, 1.0, 2, &second);

  olyEngineDestroy(fixture.engine);
  fixture.engine = nullptr;

  CHECK(discardsOf(1) == 1);
  CHECK(discardsOf(2) == 1);
  CHECK(g_kinds.size() == 2);
  CHECK(g_userData == std::vector<void*>{&fixture, &fixture});
}

TEST_CASE("script and native tasks in due order") {
  EngineFixture fixture;
  OlyTaskHandle task{};

  olyEngineScheduleScriptTask(fixture.engine, 0.0, 0.0, 1, &task);
  oly::capi::engineOf(fixture.engine).schedule().after(1.0 / 60, nativeTask);
  olyEngineScheduleScriptTask(fixture.engine, 2.0 / 60, 0.0, 2, &task);

  for (int step = 0; step <= 3; ++step) {
    olyEngineFrame(fixture.engine, static_cast<double>(step) / 60);
  }

  CHECK(g_order == std::vector<std::string>{"s", "n", "s"});
  CHECK(fixture.invariantsHold());
}

OLY_STATE_HOOK(capiNamedEnter) {
  g_order.push_back("ne");
}

TEST_CASE("olyEngineState starts at OLY_NO_STATE and changes in step 5") {
  EngineFixture fixture;

  CHECK(olyEngineState(fixture.engine, capiGame().id) == OLY_NO_STATE);

  olyEngineRequestState(fixture.engine, capiGame().id, PlayingState);

  CHECK(olyEngineState(fixture.engine, capiGame().id) == OLY_NO_STATE);

  fixture.next();

  CHECK(olyEngineState(fixture.engine, capiGame().id) == PlayingState);
  CHECK(fixture.invariantsHold());
}

TEST_CASE("script hook: OLY_SCRIPT_STATE_HOOK with the hookId and the other state") {
  EngineFixture fixture;
  const uint32_t enterPlaying = olyEngineAddScriptStateHook(fixture.engine, OLY_STATE_ENTER, capiGame().id, PlayingState, "enterPlaying");
  const uint32_t exitMenu = olyEngineAddScriptStateHook(fixture.engine, OLY_STATE_EXIT, capiGame().id, MenuState, "exitMenu");

  olyEngineRequestState(fixture.engine, capiGame().id, MenuState);
  fixture.next();
  fixture.next();

  g_kinds.clear();
  g_eventCounts.clear();
  g_invocations.clear();

  olyEngineRequestState(fixture.engine, capiGame().id, PlayingState);
  fixture.next();

  CHECK(g_kinds == std::vector<uint32_t>{OLY_SCRIPT_STATE_HOOK, OLY_SCRIPT_STATE_HOOK});
  CHECK(g_eventCounts == std::vector<uint32_t>{PlayingState, MenuState});

  REQUIRE(g_invocations.size() == 2);
  CHECK(g_invocations[0].second == exitMenu);
  CHECK(g_invocations[1].second == enterPlaying);
  CHECK(fixture.invariantsHold());
}

TEST_CASE("native hook by name and OLY_INVALID_STATE_HOOK for an unknown name") {
  EngineFixture fixture;
  const uint32_t named = olyEngineAddNativeStateHook(fixture.engine, OLY_STATE_ENTER, capiGame().id, MenuState, "capiNamedEnter");
  const uint32_t unknown = olyEngineAddNativeStateHook(fixture.engine, OLY_STATE_ENTER, capiGame().id, MenuState, "doesNotExist");

  fixture.next();
  fixture.next();

  CHECK(named != OLY_INVALID_STATE_HOOK);
  CHECK(unknown == OLY_INVALID_STATE_HOOK);

  CHECK(g_order == std::vector<std::string>{"ne"});
  CHECK(fixture.invariantsHold());
}

TEST_CASE("state mask on system and handler; 0 removes the restriction") {
  EngineFixture fixture;
  const uint32_t system = olyEngineAddScriptSystem(fixture.engine, 1, "restricted");
  const uint32_t handler = olyEngineAddScriptHandler(fixture.engine, 0, "restricted");

  olyEngineSetSystemStates(fixture.engine, system, capiGame().id, 1u << PlayingState);
  olyEngineSetHandlerStates(fixture.engine, handler, capiGame().id, 1u << PlayingState);
  emitValue(fixture.engine, 1);

  fixture.next();

  CHECK(countKind(OLY_SCRIPT_SYSTEM) == 0);
  CHECK(countKind(OLY_SCRIPT_HANDLER) == 0);

  olyEngineRequestState(fixture.engine, capiGame().id, PlayingState);
  fixture.next();
  emitValue(fixture.engine, 2);
  fixture.next();

  CHECK(countKind(OLY_SCRIPT_SYSTEM) == 1);
  CHECK(countKind(OLY_SCRIPT_HANDLER) == 1);

  olyEngineSetSystemStates(fixture.engine, system, capiGame().id, 0);
  olyEngineRequestState(fixture.engine, capiGame().id, MenuState);
  fixture.next();
  fixture.next();

  CHECK(countKind(OLY_SCRIPT_SYSTEM) == 3);
  CHECK(fixture.invariantsHold());
}

TEST_CASE("olyDirectSpawn in a script handler is born unscoped and survives the switch") {
  EngineFixture fixture;

  olyEngineAddScriptHandler(fixture.engine, 0, "spawner");
  g_action = spawnOnce;
  g_actionKind = OLY_SCRIPT_HANDLER;

  olyEngineRequestState(fixture.engine, capiGame().id, MenuState);
  fixture.next();
  fixture.next();

  emitValue(fixture.engine, 1);
  fixture.next();

  OlyWorld* world = olyEngineWorld(fixture.engine);

  CHECK(olyEntityIsAlive(world, g_created.index, g_created.generation) == 1);

  olyEngineRequestState(fixture.engine, capiGame().id, PlayingState);
  fixture.next();

  CHECK(olyEntityIsAlive(world, g_created.index, g_created.generation) == 1);
  CHECK(fixture.invariantsHold());
}

TEST_CASE("olyContextScopeTo in a script system (deferred) and in a script handler (direct)") {
  EngineFixture fixture;

  olyEngineAddScriptSystem(fixture.engine, 1, "scoper");
  olyEngineAddScriptHandler(fixture.engine, 0, "scoper");
  g_action = spawnAndScopeOnce;

  olyEngineRequestState(fixture.engine, capiGame().id, MenuState);
  fixture.next();
  fixture.next();

  const OlyEntity scopedBySystem = g_created;

  g_actionKind = OLY_SCRIPT_HANDLER;
  g_actionCalls = 0;

  emitValue(fixture.engine, 1);
  fixture.next();

  const OlyEntity scopedByHandler = g_createdByHandler;

  olyEngineRequestState(fixture.engine, capiGame().id, PlayingState);
  fixture.next();

  OlyWorld* world = olyEngineWorld(fixture.engine);

  CHECK(olyEntityIsAlive(world, scopedBySystem.index, scopedBySystem.generation) == 0);
  CHECK(olyEntityIsAlive(world, scopedByHandler.index, scopedByHandler.generation) == 0);
  CHECK(fixture.invariantsHold());
}

TEST_CASE("olyEngineScopeTaskTo cancels the script task on the switch, leaves an unscoped one, and returns 0 for a non-pending task") {
  EngineFixture fixture;

  olyEngineRequestState(fixture.engine, capiGame().id, MenuState);
  fixture.next();
  fixture.next();

  OlyTaskHandle scoped{};
  OlyTaskHandle unscoped{};

  olyEngineScheduleScriptTask(fixture.engine, 100.0, 0.0, 11, &scoped);
  olyEngineScheduleScriptTask(fixture.engine, 100.0, 0.0, 12, &unscoped);

  OlyTaskHandle canceled{};

  olyEngineScheduleScriptTask(fixture.engine, 100.0, 0.0, 13, &canceled);
  olyEngineCancelTask(fixture.engine, canceled.slot, canceled.generation);

  const int32_t scopedResult = olyEngineScopeTaskTo(fixture.engine, scoped.slot, scoped.generation, capiGame().id);
  const int32_t canceledResult = olyEngineScopeTaskTo(fixture.engine, canceled.slot, canceled.generation, capiGame().id);

  olyEngineRequestState(fixture.engine, capiGame().id, PlayingState);
  fixture.next();

  CHECK(scopedResult == 1);
  CHECK(canceledResult == 0);

  CHECK(olyEngineIsTaskPending(fixture.engine, unscoped.slot, unscoped.generation) == 1);
  CHECK(olyEngineIsTaskPending(fixture.engine, scoped.slot, scoped.generation) == 0);

  CHECK(discardsOf(11) == 1);
  CHECK(discardsOf(12) == 0);

  olyEngineCancelTask(fixture.engine, unscoped.slot, unscoped.generation);

  CHECK(fixture.invariantsHold());
}

TEST_CASE("olyEngineSave and olyEngineRestore round-trip a world") {
  EngineFixture source;
  OlyWorld* sourceWorld = olyEngineWorld(source.engine);
  OlyEntity entity{};

  olyEntitySpawn(sourceWorld, &entity);

  CapiIdentified value{42};

  olyComponentAdd(sourceWorld, entity.index, entity.generation, oly::ecs::componentId<CapiIdentified>(), &value);

  source.step();

  const uint32_t size = olyEngineSave(source.engine);
  const std::vector<uint8_t> bytes(olyEngineSaveData(source.engine), olyEngineSaveData(source.engine) + size);

  EngineFixture target;
  const int32_t loaded = olyEngineRestore(target.engine, bytes.data(), size);

  CHECK(size > 0);
  CHECK(loaded == 1);
  CHECK(std::string(olyEngineLoadRefusal(target.engine)).empty());
  CHECK(olyEngineLoadReportCount(target.engine, 0) == 0);
  CHECK(olyEngineTime(target.engine) == doctest::Approx(olyEngineTime(source.engine)));

  OlyWorld* targetWorld = olyEngineWorld(target.engine);

  CHECK(olyEntityIsAlive(targetWorld, entity.index, entity.generation) == 1);

  const auto* restored = static_cast<const CapiIdentified*>(olyComponentGet(targetWorld, entity.index, entity.generation, oly::ecs::componentId<CapiIdentified>()));

  REQUIRE(restored != nullptr);
  CHECK(restored->value == 42);

  CHECK(source.invariantsHold());
  CHECK(target.invariantsHold());
}

TEST_CASE("a refused restore names the cause") {
  EngineFixture fixture;
  const uint8_t garbage[8] = {'N', 'O', 'P', 'E', 1, 0, 0, 0};

  const int32_t loaded = olyEngineRestore(fixture.engine, garbage, sizeof(garbage));

  CHECK(loaded == 0);
  CHECK(std::string(olyEngineLoadRefusal(fixture.engine)).contains("magic"));
  CHECK(fixture.invariantsHold());
}

TEST_CASE("olyEngineCreate passes archetypeIdleCollections: with 1 an emptied archetype is removed at the next step") {
  struct Marked {
    uint32_t value;
  };

  EngineFixture fixture(1, 1);
  oly::ecs::World& world = oly::capi::worldOf(olyEngineWorld(fixture.engine));
  const oly::ecs::Entity entity = world.spawn(Marked{7});

  fixture.next();

  CHECK(oly::ecs::archetypeRemovalCount(world) == 0);

  world.destroy(entity);
  fixture.next();

  CHECK(oly::ecs::archetypeRemovalCount(world) == 1);
  CHECK(fixture.invariantsHold());
}

// The web build has no threads: its pool takes only a threadCount of 1.
#if !defined(__EMSCRIPTEN__)
TEST_CASE("an engine created with 4 threads runs 10 frames like one created with 1") {
  std::vector<std::string> orders;
  std::vector<size_t> invocationCounts;

  for (const uint32_t threadCount : {1u, 4u}) {
    EngineFixture fixture(threadCount);
    const uint32_t first = olyEngineAddScriptSystem(fixture.engine, 1, "s1");
    const uint32_t native = olyEngineAddNativeSystem(fixture.engine, 1, "capiTestNative");

    olyEngineOrderSystems(fixture.engine, first, native);

    for (int frame = 0; frame < 10; ++frame) {
      fixture.next();
    }

    std::string order;

    for (const std::string& entry : g_order) {
      order += entry;
    }

    orders.push_back(order);
    invocationCounts.push_back(g_invocations.size());

    CHECK(fixture.invariantsHold());
  }

  CHECK(!orders[0].empty());
  CHECK(orders[0] == orders[1]);
  CHECK(invocationCounts[0] == invocationCounts[1]);
}

#endif
