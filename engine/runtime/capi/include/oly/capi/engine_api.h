#pragma once

#include <stdint.h>

#include "oly/capi/c_api.h"

typedef struct OlyEngine OlyEngine;

#define OLY_INVALID_SYSTEM 0xFFFFFFFFu
#define OLY_INVALID_HANDLER 0xFFFFFFFFu
#define OLY_HANDLER_TYPE_MISMATCH 0xFFFFFFFEu

// `kind` of a script call: what the invoker runs and the meaning of `id`, `events` and `eventCount` (OlyScriptInvoker).
#define OLY_SCRIPT_SYSTEM 0u
#define OLY_SCRIPT_HANDLER 1u
#define OLY_SCRIPT_TASK 2u
#define OLY_SCRIPT_TASK_DISCARD 3u
#define OLY_SCRIPT_STATE_HOOK 4u

#define OLY_NO_STATE 0xFFFFFFFFu
#define OLY_INVALID_STATE_HOOK 0xFFFFFFFFu
#define OLY_STATE_ENTER 0u
#define OLY_STATE_EXIT 1u

typedef struct OlyTaskHandle {
  uint32_t slot;
  uint32_t generation;
} OlyTaskHandle;

// Mirror of oly::input::ActionState (12 B per action): JS reads the snapshot straight from the heap.
typedef struct OlyActionState {
  float x;
  float y;
  uint32_t flags;
} OlyActionState;

#define OLY_ACTION_PRESSED 1u
#define OLY_ACTION_HELD 2u
#define OLY_ACTION_RELEASED 4u
#define OLY_ACTION_VALID 8u

#ifdef __cplusplus
extern "C" {
#endif

// Runs the script code of one engine. `kind` is OLY_SCRIPT_SYSTEM (`id` is the system; `events` null and `eventCount`
// 0), OLY_SCRIPT_HANDLER (`id` is the handler; `events` is the batch, with the event struct's layout), OLY_SCRIPT_TASK
// (`id` is the task's scriptId; `events` null and `eventCount` 1 on the last run, 0 on the others),
// OLY_SCRIPT_TASK_DISCARD (`id` is the scriptId; `events` null and `eventCount` 0) or OLY_SCRIPT_STATE_HOOK (`id` is
// the hookId; `events` null and `eventCount` is the state on the other side of the switch). `userData` is the pointer
// given to olyEngineSetScriptInvoker.
typedef void (*OlyScriptInvoker)(void* userData, OlyEngine* engine, uint32_t kind, uint32_t id, const void* events, uint32_t eventCount);

// fixedHz, maxStepsPerFrame and maxEventRounds must be positive (OLY_ASSERT). archetypeIdleCollections is the number of fixed
// steps an archetype stays empty before the world removes it (0 never removes). pipelined non-zero runs the fixed steps on a
// simulation thread while the render phases run (OLY_ASSERT on a build without threads); the world is then read or written
// between two olyEngineFrame calls only after olyEngineWaitForSimulation. Declares the schema with
// oly::app::declareSchema: the event's index in the schema is its event type, its action ids come from olyResolveAction and
// its machines from olyResolveMachine.
OLY_API OlyEngine* olyEngineCreate(double fixedHz, uint32_t maxStepsPerFrame, uint32_t maxEventRounds, uint32_t threadCount, uint32_t archetypeIdleCollections, int32_t pipelined);
OLY_API void olyEngineDestroy(OlyEngine* engine);
// Owned by the engine: valid until olyEngineDestroy and never passed to olyWorldDestroy.
OLY_API OlyWorld* olyEngineWorld(OlyEngine* engine);
// `invoker` is not null (OLY_ASSERT). Valid inside and outside olyEngineFrame: the next script call uses it. Before
// the first olyEngineSetScriptInvoker on an engine, a script call is a contract violation (OLY_ASSERT with kind and id).
// olyEngineDestroy calls the invoker with OLY_SCRIPT_TASK_DISCARD for each pending script task, so `userData` must stay
// valid until then. During those calls the invoker must not call any oly* function on that engine: it is being destroyed.
OLY_API void olyEngineSetScriptInvoker(OlyEngine* engine, OlyScriptInvoker invoker, void* userData);

// Contract of the loop, pause and hidden tab: that of oly::app::Engine (oly/app/engine.hpp).
OLY_API void olyEngineFrame(OlyEngine* engine, double nowSeconds);
// Returns when no fixed step runs. Call it before any read or write of the world of a pipelined engine between two frames; it
// returns at once on an engine that is not pipelined.
OLY_API void olyEngineWaitForSimulation(OlyEngine* engine);
OLY_API void olyEngineSetHidden(OlyEngine* engine, int32_t hidden);
OLY_API void olyEnginePause(OlyEngine* engine);
OLY_API void olyEngineResume(OlyEngine* engine);
OLY_API int32_t olyEngineIsPaused(OlyEngine* engine);
OLY_API double olyEngineTime(OlyEngine* engine);
OLY_API double olyEngineFixedDeltaTime(OlyEngine* engine);
OLY_API double olyEngineInterpolation(OlyEngine* engine);

// `phase` numbers a built-in phase: 0 UpdateBefore, 1 Update, 2 UpdateAfter, 3 Render, 4 RebuildDerived (which runs
// once, on the first frame), 5 Extract (which runs once per frame, before Render, and may read the World); a phase a plugin
// declares has no number. Any other value is a contract violation (OLY_ASSERT,
// "phase=<phase> out of range (0..5)"), and so is registering
// during olyEngineFrame. OLY_INVALID_SYSTEM if there is no native system with that name (registered by OLY_SYSTEM). The
// system carries the access its parameters declare, so it must be ordered against the systems of its phase that conflict
// with it.
OLY_API uint32_t olyEngineAddNativeSystem(OlyEngine* engine, uint32_t phase, const char* name);
// The system is called by the engine's script invoker with the id returned here. A script system is exclusive: it
// conflicts with every other system of its phase, so it must be ordered against each of them. It takes the World, so in phase
// 3 (Render) the first olyEngineFrame refuses it: a script system draws in 5 (Extract).
OLY_API uint32_t olyEngineAddScriptSystem(OlyEngine* engine, uint32_t phase, const char* name);
// `first` runs before `second`: in the same phase, or in phases in that order. Checked when registration closes, at the first
// olyEngineFrame (a cycle or an unordered conflict is an OLY_ASSERT).
OLY_API void olyEngineOrderSystems(OlyEngine* engine, uint32_t firstSystemId, uint32_t secondSystemId);
// `otherSystem` is a name, of a system registered now or later, a plugin's included. `before` is 1 when the system runs before it
// and 0 when it runs after it. `otherSystem` is not null (OLY_ASSERT).
OLY_API void olyEngineOrderSystemByName(OlyEngine* engine, uint32_t systemId, int32_t before, const char* otherSystem);
OLY_API void olyEngineSetWhilePaused(OlyEngine* engine, uint32_t systemId, int32_t whilePaused);

// eventType is what olyResolveEvent returned (OLY_ASSERT when out of range). Copies the event (the type's size) into the queue; valid inside and outside
// olyEngineFrame. Emitted events are dispatched in step 4 of the fixed step, batched by type.
OLY_API void olyEngineEmit(OlyEngine* engine, uint32_t eventType, const void* value);
// OLY_INVALID_HANDLER if there is no native handler with that name (registered by OLY_HANDLER) and
// OLY_HANDLER_TYPE_MISMATCH if the named handler is for another event type. Registering during olyEngineFrame is an error.
OLY_API uint32_t olyEngineAddNativeHandler(OlyEngine* engine, uint32_t eventType, const char* name);
// The handler is called by the script invoker once per batch, with the id returned here.
OLY_API uint32_t olyEngineAddScriptHandler(OlyEngine* engine, uint32_t eventType, const char* name);

// Script task on the game clock. intervalSeconds 0 schedules an after; greater than 0, an every with the first
// firing at delaySeconds. Valid inside and outside olyEngineFrame. The invoker receives OLY_SCRIPT_TASK on each firing
// (eventCount is 1 on the last run of an after) and OLY_SCRIPT_TASK_DISCARD, once, when the task leaves the queue without
// its last run (cancellation or olyEngineDestroy). The Scheduler asserts apply (invalid delay and interval).
OLY_API void olyEngineScheduleScriptTask(OlyEngine* engine, double delaySeconds, double intervalSeconds, uint32_t scriptId, OlyTaskHandle* out);
// 1 if the task was pending; 0 if it already finished, was canceled or the handle belongs to an older task of the slot.
OLY_API int32_t olyEngineCancelTask(OlyEngine* engine, uint32_t slot, uint32_t generation);
OLY_API int32_t olyEngineIsTaskPending(OlyEngine* engine, uint32_t slot, uint32_t generation);

// Machines: olyEngineCreate declares the machines of the schema. `machine` is what olyResolveMachine returned, `state` the index that
// olyResolveState returned. The request is valid inside and outside olyEngineFrame (the last one wins) and the switch happens in
// step 5. A machine the engine did not declare or a state out of range is a contract violation (OLY_ASSERT).
OLY_API void olyEngineRequestState(OlyEngine* engine, uint32_t machine, uint32_t state);
// OLY_NO_STATE while the machine is not active (before the first step, or outside the state it is bound under).
OLY_API uint32_t olyEngineState(OlyEngine* engine, uint32_t machine);
// `child` exists only while `parentMachine` is in `parentState`; before the first frame.
OLY_API void olyEngineBindSubMachine(OlyEngine* engine, uint32_t child, uint32_t parentMachine, uint32_t parentState);
// One bit per state of `machine`; stateMask 0 removes the restriction on that machine. The restrictions of several machines are ANDed.
// A mask with the bit of an undeclared state is a contract violation.
OLY_API void olyEngineSetSystemStates(OlyEngine* engine, uint32_t systemId, uint32_t machine, uint32_t stateMask);
OLY_API void olyEngineSetHandlerStates(OlyEngine* engine, uint32_t handlerId, uint32_t machine, uint32_t stateMask);
// `when` is OLY_STATE_ENTER or OLY_STATE_EXIT (any other value is a contract violation). The native one returns OLY_INVALID_STATE_HOOK if
// there is no hook with that name (OLY_STATE_HOOK). The script one calls the engine's invoker with (OLY_SCRIPT_STATE_HOOK,
// hookId, NULL, other), where `other` is the index of the state of the same machine on the other side of the switch (OLY_NO_STATE on a start or a stop): the source one in an OLY_STATE_ENTER and the destination one
// in an OLY_STATE_EXIT. The hook's side is olyEngineState at the time of the call.
OLY_API uint32_t olyEngineAddNativeStateHook(OlyEngine* engine, uint32_t when, uint32_t machine, uint32_t state, const char* name);
OLY_API uint32_t olyEngineAddScriptStateHook(OlyEngine* engine, uint32_t when, uint32_t machine, uint32_t state, const char* name);
// Only inside a script handler, task or hook; the entity is born unscoped.
OLY_API void olyDirectSpawn(OlyEngine* engine, OlyEntity* out);
// The entity is destroyed when `machine` (what olyResolveMachine returned) changes state or stops; the machine must be declared and active.
// Inside a script system it is deferred; in a script handler, task or hook it is direct (the entity must be alive).
OLY_API void olyContextScopeTo(OlyEngine* engine, uint32_t index, uint32_t generation, uint32_t machine);
// 1 if the task was pending and is now cancelled, with discard, when `machine` changes state or stops; 0 if it is not pending.
OLY_API int32_t olyEngineScopeTaskTo(OlyEngine* engine, uint32_t slot, uint32_t generation, uint32_t machine);

// Actions: olyEngineCreate declares, after the events, all those from oly::capi::schemaActions(); `action` is what
// olyResolveAction returned (a per-process ActionId). `button` is a HID usage (page in the high 16 bits). Binding checks that the action is declared
// in this Engine and its kind (OLY_ASSERT); clearing checks only that it is declared. Valid inside and outside olyEngineFrame.
OLY_API void olyEngineBindButton(OlyEngine* engine, uint32_t action, uint32_t button);
OLY_API void olyEngineBindAxis2d(OlyEngine* engine, uint32_t action, uint32_t up, uint32_t down, uint32_t left, uint32_t right);
OLY_API void olyEngineClearBindings(OlyEngine* engine, uint32_t action);
OLY_API int32_t olyEngineIsBound(OlyEngine* engine, uint32_t button);
// Host input: enters the queue and only becomes action state at the capture of the next step.
OLY_API void olyEngineButtonDown(OlyEngine* engine, uint32_t button);
OLY_API void olyEngineButtonUp(OlyEngine* engine, uint32_t button);
OLY_API void olyEnginePointerMove(OlyEngine* engine, float x, float y);
OLY_API void olyEngineReleaseAll(OlyEngine* engine);
// One OlyActionState per ActionId from 0 to the highest declared (an undeclared slot is zero); stable until olyEngineDestroy because all actions are
// declared at creation. A client reads slot ActionId.
OLY_API const OlyActionState* olyEngineActionSnapshot(OlyEngine* engine);

// Save and restore: the contract of oly::app::Engine::save and Engine::restore (oly/app/save.hpp). olyEngineSave writes the save
// and returns its size; olyEngineSaveData points at it, and both stay valid until the next olyEngineSave or olyEngineDestroy.
OLY_API uint32_t olyEngineSave(OlyEngine* engine);
OLY_API const uint8_t* olyEngineSaveData(OlyEngine* engine);
// Returns 1 when the save was loaded and 0 when it was refused (the engine is then unchanged). The report stays readable until
// the next olyEngineRestore or olyEngineDestroy. A broken precondition is an OLY_ASSERT, as for Engine::restore.
OLY_API int32_t olyEngineRestore(OlyEngine* engine, const uint8_t* bytes, uint32_t size);
// "" when the save was loaded; otherwise why it was refused.
OLY_API const char* olyEngineLoadRefusal(OlyEngine* engine);
// list: 0 droppedTypes, 1 droppedFields, 2 zeroedFields, 3 droppedMachines, 4 startedMachines; any other list, or an index at or
// above the count, is a contract violation (OLY_ASSERT). An item is NUL-terminated and valid until the next olyEngineRestore.
OLY_API uint32_t olyEngineLoadReportCount(OlyEngine* engine, uint32_t list);
OLY_API const char* olyEngineLoadReportItem(OlyEngine* engine, uint32_t list, uint32_t index);

// Only valid inside a script system (outside it, OLY_ASSERT). Changes deferred until the end of the phase.
OLY_API void olySystemSpawn(OlyEngine* engine, OlyEntity* out);
OLY_API void olySystemDestroy(OlyEngine* engine, uint32_t index, uint32_t generation);
OLY_API void olySystemAdd(OlyEngine* engine, uint32_t index, uint32_t generation, uint32_t componentId, void* value);
OLY_API void olySystemRemove(OlyEngine* engine, uint32_t index, uint32_t generation, uint32_t componentId);

#ifdef __cplusplus
}
#endif
