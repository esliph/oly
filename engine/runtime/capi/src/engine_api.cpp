#include "oly/capi/engine_api.h"

#include <cstddef>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "handles.hpp"
#include "oly/app/game.hpp"
#include "oly/app/handler.hpp"
#include "oly/app/order.hpp"
#include "oly/app/state_context.hpp"
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/app/task_context.hpp"
#include "oly/capi/engine.hpp"
#include "oly/capi/schema_registry.hpp"
#include "oly/core/assert.hpp"

static_assert(sizeof(OlyActionState) == sizeof(oly::input::ActionState) && offsetof(OlyActionState, x) == offsetof(oly::input::ActionState, x) && offsetof(OlyActionState, y) == offsetof(oly::input::ActionState, y) && offsetof(OlyActionState, flags) == offsetof(oly::input::ActionState, flags), "OlyActionState must have the layout of oly::input::ActionState");
static_assert(OLY_ACTION_PRESSED == oly::input::ActionPressed && OLY_ACTION_HELD == oly::input::ActionHeld && OLY_ACTION_RELEASED == oly::input::ActionReleased && OLY_ACTION_VALID == oly::input::ActionValid, "OLY_ACTION_* must match oly::input::Action*");

namespace oly::capi {

  void missingScriptInvoker([[maybe_unused]] void* userData, [[maybe_unused]] OlyEngine* engine, [[maybe_unused]] uint32_t kind, [[maybe_unused]] uint32_t id, [[maybe_unused]] const void* events, [[maybe_unused]] uint32_t eventCount) {
    OLY_ASSERT(false, "script called with no invoker installed (olyEngineSetScriptInvoker) kind={} id={}", kind, id);
  }

  namespace {

    void invokeScript(OlyEngine* engine, uint32_t kind, uint32_t id, const void* events, uint32_t eventCount) {
      engine->scriptInvoker(engine->scriptUserData, engine, kind, id, events, eventCount);
    }

    // Exclusive (it takes the World), so the engine runs it alone and every system of its phase must be ordered against it.
    void runScriptSystem(oly::ecs::World&, oly::app::Commands commands, oly::app::Res<ScriptHost> host, const oly::app::SystemInfo& self) {
      OlyEngine* engine = host->engine;

      engine->currentCommands = &commands;
      invokeScript(engine, OLY_SCRIPT_SYSTEM, self.id, nullptr, 0);
      engine->currentCommands = nullptr;
    }

    // Holds the current direct context for olyDirectSpawn and olyContextScopeTo and restores the previous one on exit.
    class DirectContextScope {
     private:
      OlyEngine* engine_;
      oly::app::DirectContext* previous_;

     public:
      DirectContextScope(OlyEngine* engine, oly::app::DirectContext& context) noexcept
        : engine_(engine),
          previous_(engine->directContext) {
        engine->directContext = &context;
      }
      DirectContextScope(const DirectContextScope&) = delete;
      DirectContextScope& operator=(const DirectContextScope&) = delete;
      ~DirectContextScope() {
        engine_->directContext = previous_;
      }
    };

    void runScriptHandler(oly::app::HandlerContext& context) {
      OlyEngine* engine = static_cast<OlyEngine*>(context.userData());

      DirectContextScope scope(engine, context);

      invokeScript(engine, OLY_SCRIPT_HANDLER, context.handlerId(), context.eventData(), context.eventCount());
    }

    void runScriptStateHook(oly::app::StateContext& context) {
      OlyEngine* engine = static_cast<OlyEngine*>(context.userData());
      const uint32_t otherSide = context.entering() ? context.fromState().index : context.toState().index;

      DirectContextScope scope(engine, context);

      invokeScript(engine, OLY_SCRIPT_STATE_HOOK, context.hookId(), nullptr, otherSide);
    }

    struct ScriptTaskPayload {
      OlyEngine* engine;
      uint32_t scriptId;
    };

    void runScriptTask(oly::app::TaskContext& context) {
      const ScriptTaskPayload& payload = context.payload<ScriptTaskPayload>();

      DirectContextScope scope(payload.engine, context);

      invokeScript(payload.engine, OLY_SCRIPT_TASK, payload.scriptId, nullptr, context.lastRun() ? 1 : 0);
    }

    void discardScriptTask(void* payload) {
      const ScriptTaskPayload& task = *static_cast<ScriptTaskPayload*>(payload);

      invokeScript(task.engine, OLY_SCRIPT_TASK_DISCARD, task.scriptId, nullptr, 0);
    }

    uint32_t checkedEventType([[maybe_unused]] OlyEngine* engine, uint32_t eventType, [[maybe_unused]] const char* operation) {
      OLY_ASSERT(eventType < engine->engine.eventTypeCount(), "{}: eventType={} out of range (0..{})", operation, eventType, engine->engine.eventTypeCount() - 1);
      return eventType;
    }

    oly::app::Commands& currentCommands(OlyEngine* engine, [[maybe_unused]] const char* operation) {
      OLY_ASSERT(engine->currentCommands != nullptr, "{}: called outside a system", operation);
      return *engine->currentCommands;
    }

    void checkedAction([[maybe_unused]] const oly::input::ActionMap& actions, [[maybe_unused]] uint32_t action, [[maybe_unused]] oly::input::ActionKind expected, [[maybe_unused]] const char* operation) {
      OLY_ASSERT(actions.declared(action), "{}: action={} is not declared in this Engine", operation, action);
      OLY_ASSERT(oly::input::actionKind(action) == expected, "{}: action={} ({}) has a kind other than the expected one ({})", operation, action, oly::input::actionName(action), std::to_underlying(expected));
    }

    // The phase numbers of the C API: the six built-in phases, in the order of olyEngineAddNativeSystem.
    [[maybe_unused]] constexpr uint32_t BuiltInPhaseCount = 6;

    oly::app::ScheduleKey builtInPhase(uint32_t phase, [[maybe_unused]] const char* operation) {
      OLY_ASSERT(phase < BuiltInPhaseCount, "{}: phase={} out of range (0..{})", operation, phase, BuiltInPhaseCount - 1);

      switch (phase) {
        case 0:
          return oly::app::scheduleKey<oly::app::UpdateBefore>();
        case 1:
          return oly::app::scheduleKey<oly::app::Update>();
        case 2:
          return oly::app::scheduleKey<oly::app::UpdateAfter>();
        case 3:
          return oly::app::scheduleKey<oly::app::Render>();
        case 4:
          return oly::app::scheduleKey<oly::app::RebuildDerived>();
        default:
          return oly::app::scheduleKey<oly::app::Extract>();
      }
    }

    const std::vector<std::string>& reportList(const OlyEngine* engine, uint32_t list, [[maybe_unused]] const char* operation) {
      OLY_ASSERT(list <= 4, "{}: list={} out of range (0..4)", operation, list);

      switch (list) {
        case 0:
          return engine->loadReport.droppedTypes;
        case 1:
          return engine->loadReport.droppedFields;
        case 2:
          return engine->loadReport.zeroedFields;
        case 3:
          return engine->loadReport.droppedMachines;
        default:
          return engine->loadReport.startedMachines;
      }
    }

    uint32_t checkedWhen([[maybe_unused]] uint32_t when, [[maybe_unused]] const char* operation) {
      OLY_ASSERT(when == OLY_STATE_ENTER || when == OLY_STATE_EXIT, "{}: invalid when={}", operation, when);
      return when;
    }

    oly::ecs::Entity entityOf(uint32_t index, uint32_t generation) {
      return oly::ecs::Entity{index, generation};
    }

  }

  oly::app::Engine& engineOf(OlyEngine* engine) noexcept {
    return engine->engine;
  }

}

extern "C" {
OlyEngine* olyEngineCreate(double fixedHz, uint32_t maxStepsPerFrame, uint32_t maxEventRounds, uint32_t threadCount, uint32_t archetypeIdleCollections, int32_t pipelined) {
  OlyEngine* engine = new OlyEngine(oly::app::EngineConfig{.fixedHz = fixedHz, .maxStepsPerFrame = maxStepsPerFrame, .maxEventRounds = maxEventRounds, .threadCount = threadCount, .archetypeIdleCollections = archetypeIdleCollections, .pipelined = pipelined != 0});

  engine->world.world.insertResource(oly::capi::ScriptHost{engine});

  oly::app::setUpGame(engine->engine);

  return engine;
}

void olyEngineDestroy(OlyEngine* engine) {
  delete engine;
}

OlyWorld* olyEngineWorld(OlyEngine* engine) {
  return &engine->world;
}

void olyEngineSetScriptInvoker(OlyEngine* engine, OlyScriptInvoker invoker, void* userData) {
  OLY_ASSERT(invoker != nullptr, "olyEngineSetScriptInvoker: null invoker");

  engine->scriptInvoker = invoker;
  engine->scriptUserData = userData;
}

void olyEngineWaitForSimulation(OlyEngine* engine) {
  engine->engine.waitForSimulation();
}

void olyEngineFrame(OlyEngine* engine, double nowSeconds) {
  // The steps of the previous frame may still hold these pointers.
  engine->engine.waitForSimulation();
  // After an exception from script code the pointer was left pointing to a stack that no longer exists.
  engine->currentCommands = nullptr;
  engine->directContext = nullptr;
  engine->engine.frame(nowSeconds);
}

void olyEngineSetHidden(OlyEngine* engine, int32_t hidden) {
  engine->engine.setHidden(hidden != 0);
}

void olyEnginePause(OlyEngine* engine) {
  engine->engine.pause();
}

void olyEngineResume(OlyEngine* engine) {
  engine->engine.resume();
}

int32_t olyEngineIsPaused(OlyEngine* engine) {
  return engine->engine.paused() ? 1 : 0;
}

double olyEngineTime(OlyEngine* engine) {
  return engine->engine.time();
}

double olyEngineFixedDeltaTime(OlyEngine* engine) {
  return engine->engine.fixedDeltaTime();
}

double olyEngineInterpolation(OlyEngine* engine) {
  return engine->engine.interpolation();
}

uint32_t olyEngineAddNativeSystem(OlyEngine* engine, uint32_t phase, const char* name) {
  const oly::app::ScheduleKey phaseKey = oly::capi::builtInPhase(phase, "olyEngineAddNativeSystem");
  const oly::app::SystemDescriptor* descriptor = oly::app::findNamedSystem(name);

  if (descriptor == nullptr) {
    return OLY_INVALID_SYSTEM;
  }

  return engine->engine.addSystem(phaseKey, name, *descriptor).id();
}

uint32_t olyEngineAddScriptSystem(OlyEngine* engine, uint32_t phase, const char* name) {
  const oly::app::ScheduleKey phaseKey = oly::capi::builtInPhase(phase, "olyEngineAddScriptSystem");
  return engine->engine.addSystem(phaseKey, name, oly::app::systemDescriptor<&oly::capi::runScriptSystem>()).id();
}

void olyEngineOrderSystems(OlyEngine* engine, uint32_t firstSystemId, uint32_t secondSystemId) {
  engine->engine.orderSystems(firstSystemId, secondSystemId);
}

void olyEngineOrderSystemByName(OlyEngine* engine, uint32_t systemId, int32_t before, const char* otherSystem) {
  OLY_ASSERT(otherSystem != nullptr, "olyEngineOrderSystemByName system={}: null otherSystem", systemId);

  oly::app::SystemBuilder system(engine->engine, systemId);

  if (before != 0) {
    system.before(otherSystem);
  } else {
    system.after(otherSystem);
  }
}

void olyEngineSetWhilePaused(OlyEngine* engine, uint32_t systemId, int32_t whilePaused) {
  engine->engine.setWhilePaused(systemId, whilePaused != 0);
}

void olyEngineEmit(OlyEngine* engine, uint32_t eventType, const void* value) {
  engine->engine.emitById(oly::capi::checkedEventType(engine, eventType, "olyEngineEmit"), value);
}

uint32_t olyEngineAddNativeHandler(OlyEngine* engine, uint32_t eventType, const char* name) {
  const uint32_t checkedType = oly::capi::checkedEventType(engine, eventType, "olyEngineAddNativeHandler");
  const oly::app::NamedHandler* named = oly::app::findNamedHandler(name);

  if (named == nullptr) {
    return OLY_INVALID_HANDLER;
  }

  if (engine->engine.eventTypeOf(named->eventKey) != checkedType) {
    return OLY_HANDLER_TYPE_MISMATCH;
  }

  return engine->engine.onById(checkedType, name, named->function);
}

uint32_t olyEngineAddScriptHandler(OlyEngine* engine, uint32_t eventType, const char* name) {
  const uint32_t checkedType = oly::capi::checkedEventType(engine, eventType, "olyEngineAddScriptHandler");
  return engine->engine.onById(checkedType, name, &oly::capi::runScriptHandler, engine);
}

void olyEngineScheduleScriptTask(OlyEngine* engine, double delaySeconds, double intervalSeconds, uint32_t scriptId, OlyTaskHandle* out) {
  const oly::app::TaskHandle task = engine->engine.schedule().schedule(delaySeconds, intervalSeconds, &oly::capi::runScriptTask, oly::app::TaskPayload::of(oly::capi::ScriptTaskPayload{engine, scriptId}), &oly::capi::discardScriptTask);

  out->slot = task.slot;
  out->generation = task.generation;
}

int32_t olyEngineCancelTask(OlyEngine* engine, uint32_t slot, uint32_t generation) {
  return engine->engine.schedule().cancel(oly::app::TaskHandle{slot, generation}) ? 1 : 0;
}

int32_t olyEngineIsTaskPending(OlyEngine* engine, uint32_t slot, uint32_t generation) {
  return engine->engine.schedule().isPending(oly::app::TaskHandle{slot, generation}) ? 1 : 0;
}

int32_t olyEngineScopeTaskTo(OlyEngine* engine, uint32_t slot, uint32_t generation, uint32_t machine) {
  return engine->engine.schedule().scopeTo(oly::app::TaskHandle{slot, generation}, oly::app::Machine{machine}) ? 1 : 0;
}

void olyEngineRequestState(OlyEngine* engine, uint32_t machine, uint32_t state) {
  engine->engine.requestState(oly::app::State{machine, state});
}

uint32_t olyEngineState(OlyEngine* engine, uint32_t machine) {
  return engine->engine.state(oly::app::Machine{machine}).index;
}

void olyEngineBindSubMachine(OlyEngine* engine, uint32_t child, uint32_t parentMachine, uint32_t parentState) {
  engine->engine.bindSubMachine(oly::app::Machine{child}, oly::app::State{parentMachine, parentState});
}

void olyEngineSetSystemStates(OlyEngine* engine, uint32_t systemId, uint32_t machine, uint32_t stateMask) {
  engine->engine.setSystemStateMask(systemId, oly::app::Machine{machine}, stateMask);
}

void olyEngineSetHandlerStates(OlyEngine* engine, uint32_t handlerId, uint32_t machine, uint32_t stateMask) {
  engine->engine.setHandlerStateMask(handlerId, oly::app::Machine{machine}, stateMask);
}

uint32_t olyEngineAddNativeStateHook(OlyEngine* engine, uint32_t when, uint32_t machine, uint32_t state, const char* name) {
  const uint32_t hookWhen = oly::capi::checkedWhen(when, "olyEngineAddNativeStateHook");
  const oly::app::StateHookFunction function = oly::app::findNamedStateHook(name);

  if (function == nullptr) {
    return OLY_INVALID_STATE_HOOK;
  }

  if (hookWhen == OLY_STATE_ENTER) {
    return engine->engine.onEnter(oly::app::State{machine, state}, name, function);
  }

  return engine->engine.onExit(oly::app::State{machine, state}, name, function);
}

uint32_t olyEngineAddScriptStateHook(OlyEngine* engine, uint32_t when, uint32_t machine, uint32_t state, const char* name) {
  const uint32_t hookWhen = oly::capi::checkedWhen(when, "olyEngineAddScriptStateHook");

  if (hookWhen == OLY_STATE_ENTER) {
    return engine->engine.onEnter(oly::app::State{machine, state}, name, &oly::capi::runScriptStateHook, engine);
  }

  return engine->engine.onExit(oly::app::State{machine, state}, name, &oly::capi::runScriptStateHook, engine);
}

void olyEngineBindButton(OlyEngine* engine, uint32_t action, uint32_t button) {
  oly::input::ActionMap& actions = engine->engine.actions();

  oly::capi::checkedAction(actions, action, oly::input::ActionKind::Button, "olyEngineBindButton");

  actions.bind(oly::input::ButtonAction{action}, oly::input::PhysicalButton(button));
}

void olyEngineBindAxis2d(OlyEngine* engine, uint32_t action, uint32_t up, uint32_t down, uint32_t left, uint32_t right) {
  oly::input::ActionMap& actions = engine->engine.actions();

  oly::capi::checkedAction(actions, action, oly::input::ActionKind::Axis2d, "olyEngineBindAxis2d");

  const oly::input::Axis2dBinding binding{oly::input::PhysicalButton(up), oly::input::PhysicalButton(down), oly::input::PhysicalButton(left), oly::input::PhysicalButton(right)};

  actions.bind(oly::input::Axis2dAction{action}, binding);
}

void olyEngineClearBindings(OlyEngine* engine, uint32_t action) {
  oly::input::ActionMap& actions = engine->engine.actions();

  OLY_ASSERT(actions.declared(action), "olyEngineClearBindings: action={} is not declared in this Engine", action);

  actions.clearBindings(action);
}

int32_t olyEngineIsBound(OlyEngine* engine, uint32_t button) {
  return engine->engine.actions().isBound(oly::input::PhysicalButton(button)) ? 1 : 0;
}

void olyEngineButtonDown(OlyEngine* engine, uint32_t button) {
  engine->engine.actions().buttonDown(oly::input::PhysicalButton(button));
}

void olyEngineButtonUp(OlyEngine* engine, uint32_t button) {
  engine->engine.actions().buttonUp(oly::input::PhysicalButton(button));
}

void olyEnginePointerMove(OlyEngine* engine, float x, float y) {
  engine->engine.actions().pointerMove(x, y);
}

void olyEngineReleaseAll(OlyEngine* engine) {
  engine->engine.actions().releaseAll();
}

const OlyActionState* olyEngineActionSnapshot(OlyEngine* engine) {
  return reinterpret_cast<const OlyActionState*>(engine->engine.actions().snapshot().data());
}

uint32_t olyEngineSave(OlyEngine* engine) {
  engine->savedBytes = engine->engine.save();
  return static_cast<uint32_t>(engine->savedBytes.size());
}

const uint8_t* olyEngineSaveData(OlyEngine* engine) {
  return reinterpret_cast<const uint8_t*>(engine->savedBytes.data());
}

int32_t olyEngineRestore(OlyEngine* engine, const uint8_t* bytes, uint32_t size) {
  const std::span<const std::byte> save(reinterpret_cast<const std::byte*>(bytes), size);

  engine->loadReport = engine->engine.restore(save);

  return engine->loadReport.loaded() ? 1 : 0;
}

const char* olyEngineLoadRefusal(OlyEngine* engine) {
  return engine->loadReport.refusal.c_str();
}

uint32_t olyEngineLoadReportCount(OlyEngine* engine, uint32_t list) {
  return static_cast<uint32_t>(oly::capi::reportList(engine, list, "olyEngineLoadReportCount").size());
}

const char* olyEngineLoadReportItem(OlyEngine* engine, uint32_t list, uint32_t index) {
  const std::vector<std::string>& items = oly::capi::reportList(engine, list, "olyEngineLoadReportItem");

  OLY_ASSERT(index < items.size(), "olyEngineLoadReportItem: list={} index={} out of range (count {})", list, index, items.size());

  return items[index].c_str();
}

void olySystemSpawn(OlyEngine* engine, OlyEntity* out) {
  const oly::ecs::Entity entity = oly::capi::currentCommands(engine, "olySystemSpawn").spawn();

  out->index = entity.index;
  out->generation = entity.generation;
}

void olySystemDestroy(OlyEngine* engine, uint32_t index, uint32_t generation) {
  oly::capi::currentCommands(engine, "olySystemDestroy").destroy(oly::capi::entityOf(index, generation));
}

void olySystemAdd(OlyEngine* engine, uint32_t index, uint32_t generation, uint32_t componentId, void* value) {
  oly::capi::currentCommands(engine, "olySystemAdd").addById(oly::capi::entityOf(index, generation), componentId, value);
}

void olySystemRemove(OlyEngine* engine, uint32_t index, uint32_t generation, uint32_t componentId) {
  oly::capi::currentCommands(engine, "olySystemRemove").removeById(oly::capi::entityOf(index, generation), componentId);
}

void olyDirectSpawn(OlyEngine* engine, OlyEntity* out) {
  OLY_ASSERT(engine->directContext != nullptr, "olyDirectSpawn: called outside a handler, task or hook");

  const oly::ecs::Entity entity = engine->directContext->spawn();

  out->index = entity.index;
  out->generation = entity.generation;
}

void olyContextScopeTo(OlyEngine* engine, uint32_t index, uint32_t generation, uint32_t machine) {
  OLY_ASSERT(engine->directContext != nullptr || engine->currentCommands != nullptr, "olyContextScopeTo: called outside a system, handler, task or hook");

  const oly::ecs::Entity entity = oly::capi::entityOf(index, generation);

  if (engine->directContext != nullptr) {
    engine->directContext->scopeTo(entity, oly::app::Machine{machine});
  } else {
    engine->currentCommands->scopeTo(entity, oly::app::Machine{machine});
  }
}
}
