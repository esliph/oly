# C API

[Reference](../README.md#reference) · Names in each language: [Glossary](glossary.md) · Design: [The C API](../explanation/architecture/capi.md)

The C API `oly*` is what a client in another language calls to reach the core. Include `oly/capi/c_api.h` for the world and the schema, and `oly/capi/engine_api.h` for the engine; both are valid C11 and C++20. This page lists every function, type and constant of the two headers.

A **contract violation** stops on `OLY_ASSERT` in a build with asserts on. In a release build the contract is not checked and a violation is undefined behaviour ([Errors](errors.md#c)).

Every function has the `OLY_API` export mark. It is left out of the signatures below.

- [World and schema](#world-and-schema)
- [Entities and components](#entities-and-components)
- [Queries](#queries)
- [Engine and loop](#engine-and-loop)
- [Systems](#systems)
- [Events](#events)
- [Input](#input)
- [Schedule](#schedule)
- [States](#states)
- [Types](#types)
- [Constants](#constants)

## World and schema

### `olyWorldCreate`

```c
OlyWorld* olyWorldCreate(void);
```

Creates a world with no engine on top of it, for a client that only needs the ECS. The caller owns it and ends it with `olyWorldDestroy`.

### `olyWorldDestroy`

```c
void olyWorldDestroy(OlyWorld* world);
```

Destroys a world made by `olyWorldCreate`. Never pass the world of an engine (`olyEngineWorld`): `olyEngineDestroy` ends that one.

### `olyWorldCheckInvariants`

```c
int32_t olyWorldCheckInvariants(OlyWorld* world, char* message, uint32_t capacity);
```

Checks the structural invariants of the world. Returns 1 when they hold. Returns 0 when one fails, with the reason truncated into `message` and NUL-terminated. With `capacity` 0, `message` is not written.

### `olyResolveComponent`

```c
#define OLY_UNRESOLVED 0xFFFFFFFFu

uint32_t olyResolveComponent(uint32_t stableIdLow, uint32_t stableIdHigh);
uint32_t olyResolveEvent(uint32_t stableIdLow, uint32_t stableIdHigh);
uint32_t olyResolveAction(uint32_t stableIdLow, uint32_t stableIdHigh);
uint32_t olyResolveMachine(uint32_t stableIdLow, uint32_t stableIdHigh);
uint32_t olyResolveState(uint32_t stableIdLow, uint32_t stableIdHigh, uint32_t* machineOut);
uint32_t olyMachineStateCount(uint32_t machine);
```

A client names a declaration by the [stable id](../../engine/schema/format/README.md#stable-ids) of its qualified name, which crosses as two `uint32_t` halves, the low one first. Each call returns `OLY_UNRESOLVED` when the module has no declaration with that id, so a client may import fewer namespaces than the module holds.

| Call | Returns |
|---|---|
| `olyResolveComponent` | the `ComponentId` of the component or tag; it first reads the schema registry once, so every schema type is registered |
| `olyResolveEvent` | the event's index in the schema, which is also its event type in the engine (`olyEngineEmit`, `olyEngineAddNativeHandler`, `olyEngineAddScriptHandler`) |
| `olyResolveAction` | the per-process `ActionId`, from 1 (the slot of the action in `olyEngineActionSnapshot`) |
| `olyResolveMachine` | the per-process `MachineId`, from 1; a machine is named by the stable id of its qualified name, `"<namespace>::<machine>"` |
| `olyResolveState` | the index of the state in its machine, and writes the `MachineId` to `machineOut` (left unchanged when unresolved) |
| `olyMachineStateCount` | the number of states of `machine`, from `olyResolveMachine`, unchecked |

### `olyComponentSize`

```c
uint32_t olyComponentSize(uint32_t componentId);
```

Returns the size in bytes of a component, and 0 for a tag.

### `olyComponentAlignment`

```c
uint32_t olyComponentAlignment(uint32_t componentId);
```

Returns the alignment in bytes of a component.

### `olySchemaEventSize`

```c
uint32_t olySchemaEventSize(uint32_t eventIndex);
```

Returns the size in bytes of the event at `eventIndex`, which is what `olyResolveEvent` returned. The call does not check it.

### `olySchemaEventAlignment`

```c
uint32_t olySchemaEventAlignment(uint32_t eventIndex);
```

Returns the alignment in bytes of the event at `eventIndex`, with the same precondition as `olySchemaEventSize`.

### `olyActionKind`

```c
uint32_t olyActionKind(uint32_t action);
```

Returns the kind of an action: `OLY_ACTION_BUTTON`, `OLY_ACTION_AXIS2D` or `OLY_ACTION_POINTER`. `action` is what `olyResolveAction` returned; the call does not check it.

## Reflection

The calls read `oly::app::reflectionTable()` ([Reflection table](cpp/schema.md#reflection-table)): a client in another language reads the layout of any type of the schema. A type is named by its index, which `olyReflectionFind` returns from the stable id (two `uint32_t` halves, like `olyResolveComponent`) or which is below `olyReflectionCount()`. Every call that takes an `index`, a `field` or a `value` does not check it.

| Call | Returns |
|---|---|
| `uint32_t olyReflectionCount(void)` | the number of types of the table |
| `uint32_t olyReflectionFind(uint32_t stableIdLow, uint32_t stableIdHigh)` | the index of the type, or `OLY_UNRESOLVED` |
| `const char* olyReflectionName(uint32_t index)` | the qualified name, NUL-terminated, valid for the life of the module |
| `uint32_t olyReflectionKind(uint32_t index)` | an `OLY_DESCRIPTOR_*`: `COMPONENT`, `TAG`, `EVENT`, `STRUCT`, `ENUM` or `RESOURCE` (0 to 5) |
| `uint32_t olyReflectionSize(uint32_t index)`, `olyReflectionAlignment(uint32_t index)` | the size and the alignment in bytes |
| `uint32_t olyReflectionHasPadding(uint32_t index)` | 1 when the type has padding, 0 otherwise: the padding bytes are not data, so a client that copies or hashes the type by bytes must not treat them as such |
| `uint32_t olyReflectionFieldCount(uint32_t index)` | the number of fields |
| `const char* olyReflectionFieldName(uint32_t index, uint32_t field)` | the field's name, NUL-terminated |
| `void olyReflectionField(uint32_t index, uint32_t field, OlyFieldDescriptor* out)` | fills `out` |
| `uint32_t olyReflectionEnumValueCount(uint32_t index)` | the number of values of an enum, 0 for any other kind |
| `const char* olyReflectionEnumValueName(uint32_t index, uint32_t value)` | the value's name, in value order |

`OlyFieldDescriptor` has `type` (an `OLY_FIELD_*`: `F32`, `F64`, `I8`, `U8`, `I16`, `U16`, `I32`, `U32`, `I64`, `U64`, `ENTITY`, `STRUCT`, `ENUM`, 0 to 12), `offset`, `arrayLength` (0 when the field is not an array) and `typeIdLow` / `typeIdHigh`: the stable id of the struct or enum of the field or of its elements, 0 otherwise.

A hand-written schema registry also defines `oly::app::reflectionTable()`; return `{}` for a registry with no reflected type.

## Entities and components

### `olyEntitySpawn`

```c
void olyEntitySpawn(OlyWorld* world, OlyEntity* out);
```

Creates an entity with no component and writes its handle to `out`. Breaks the contract during an iteration.

### `olyEntityDestroy`

```c
void olyEntityDestroy(OlyWorld* world, uint32_t index, uint32_t generation);
```

Destroys the entity. Breaks the contract for a dead entity or during an iteration.

### `olyEntityIsAlive`

```c
int32_t olyEntityIsAlive(OlyWorld* world, uint32_t index, uint32_t generation);
```

Returns 1 if the handle names a living entity and 0 otherwise. It is the one call that accepts a dead handle.

### `olyComponentAdd`

```c
void olyComponentAdd(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId, void* value);
```

Moves the value from `value`, which holds `olyComponentSize(componentId)` bytes, into the entity. If the entity already has the component, the call replaces it. For a tag, `value` is ignored and may be `NULL`. Breaks the contract for a dead entity or during an iteration.

### `olyComponentRemove`

```c
void olyComponentRemove(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId);
```

Removes the component from the entity. Breaks the contract for a dead entity or during an iteration.

### `olyComponentHas`

```c
int32_t olyComponentHas(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId);
```

Returns 1 if the entity has the component and 0 otherwise.

### `olyComponentGet`

```c
void* olyComponentGet(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId);
```

Returns a pointer to the component's value, owned by the world. Returns `NULL` if the entity is dead, the component is absent or the component is a tag. The pointer is valid until the next structural change. The component counts as changed (it is marked with the world's change tick), whether or not the caller writes through the pointer.

## Queries

### `olyQueryCreate`

```c
OlyQuery* olyQueryCreate(OlyWorld* world, const uint32_t* componentIds, uint32_t readCount, uint32_t writeCount, uint32_t withCount, uint32_t withoutCount);
```

Returns the query for a combination of components. `componentIds` holds the read, write, with and without ids, in that order, concatenated. The query belongs to the world and has no destroy call. The world caches it by spec: the same combination returns the same pointer. In the read and write lists, an unknown, repeated or tag component is a contract violation.

### `olyQueryBegin`

```c
OlyIteration* olyQueryBegin(OlyWorld* world, OlyQuery* query, uint32_t* outBlockCount, const uintptr_t** outDescriptors);
```

Starts an iteration. `*outBlockCount` receives the number of blocks (non-empty tables), and `*outDescriptors` points to `blocks × (2 + readCount + writeCount)` values of `uintptr_t`. Each block is `[count, address of the entities, address of each column (read, then write)...]`. The descriptors stay valid until the `olyQueryEnd` of that iteration, even with nested iterations. Every `olyQueryBegin` needs an `olyQueryEnd`; until then, a structural change in the world is a contract violation. The write columns of every block count as changed (they are marked with the world's change tick) at `olyQueryBegin`; the read columns do not.

### `olyQueryEnd`

```c
void olyQueryEnd(OlyWorld* world, OlyIteration* iteration);
```

Ends the innermost open iteration. Any other order is a contract violation.

## Engine and loop

### `olyEngineCreate`

```c
OlyEngine* olyEngineCreate(double fixedHz, uint32_t maxStepsPerFrame, uint32_t maxEventRounds, uint32_t threadCount);
```

Creates an engine with its own world. `fixedHz`, `maxStepsPerFrame` and `maxEventRounds` must be positive. `threadCount` is the number of threads that run the systems of a phase side by side (`EngineConfig::threadCount`): 1 runs everything on the calling thread, and 0 is the machine's cores on `native`. A `web` build without threads accepts only 0 and 1, and 0 means 1 there. The result never depends on it. The call declares the schema with `oly::app::declareSchema`, so the index of an event in the schema is its event type, the id of an action is what `olyResolveAction` returns and the index of a state is its index in its machine, which `olyResolveState` returns. It then installs the game's plugins. The caller owns the engine and ends it with `olyEngineDestroy`.

### `olyEngineDestroy`

```c
void olyEngineDestroy(OlyEngine* engine);
```

Destroys the engine and its world. It calls the invoker with `OLY_SCRIPT_TASK_DISCARD` for each pending script task, so the `userData` of the invoker must stay valid until then. During those calls the invoker must not call any `oly*` function on that engine.

### `olyEngineWorld`

```c
OlyWorld* olyEngineWorld(OlyEngine* engine);
```

Returns the world of the engine. The engine owns it: it stays valid until `olyEngineDestroy`, and it is never passed to `olyWorldDestroy`.

### `olyEngineSetScriptInvoker`

```c
void olyEngineSetScriptInvoker(OlyEngine* engine, OlyScriptInvoker invoker, void* userData);
```

Installs the one function that runs every script system, handler, task and hook of this engine, and the pointer it receives. `invoker` must not be null. The call is valid inside and outside `olyEngineFrame`, and the next script call uses the new invoker. A script call before the first `olyEngineSetScriptInvoker` is a contract violation that names the `kind` and the `id`. How the invoker uses `kind` is in [The C API](../explanation/architecture/capi.md#the-script-invoker).

### `olyEngineFrame`

```c
void olyEngineFrame(OlyEngine* engine, double nowSeconds);
```

Runs one frame at the real time `nowSeconds`: the fixed steps that are due, then the `Render` phase. The contract of the loop is that of `oly::app::Engine` ([Engine, loop and systems](../explanation/concepts/engine-and-systems.md#the-loop)).

### `olyEngineSetHidden`

```c
void olyEngineSetHidden(OlyEngine* engine, int32_t hidden);
```

Tells the engine that the tab is hidden (non-zero) or visible (0).

### `olyEnginePause`

```c
void olyEnginePause(OlyEngine* engine);
```

Pauses the game.

### `olyEngineResume`

```c
void olyEngineResume(OlyEngine* engine);
```

Resumes the game.

### `olyEngineIsPaused`

```c
int32_t olyEngineIsPaused(OlyEngine* engine);
```

Returns 1 while the game is paused and 0 otherwise.

### `olyEngineTime`

```c
double olyEngineTime(OlyEngine* engine);
```

Returns the game time in seconds. It stops while the game is paused.

### `olyEngineFixedDeltaTime`

```c
double olyEngineFixedDeltaTime(OlyEngine* engine);
```

Returns the seconds of one fixed step, `1 / fixedHz`.

### `olyEngineInterpolation`

```c
double olyEngineInterpolation(OlyEngine* engine);
```

Returns how far, from 0 to 1, the real time is between the last fixed step and the next one.

## Systems

### `olyEngineAddNativeSystem`

```c
uint32_t olyEngineAddNativeSystem(OlyEngine* engine, uint32_t phase, const char* name);
```

Registers the C++ system that `OLY_SYSTEM` defined under `name`, in `phase`, and returns its system id. Returns `OLY_INVALID_SYSTEM` if no native system has that name. `phase` numbers a built-in phase: `0` `UpdateBefore`, `1` `Update`, `2` `UpdateAfter`, `3` `Render`, `4` `RebuildDerived`, which runs once, on the first frame ([Phases](../explanation/concepts/engine-and-systems.md#phases)); a phase a plugin declares has no number. Any other value is a contract violation (`olyEngineAddNativeSystem: phase=<phase> out of range (0..4)`). Registering during `olyEngineFrame` is a contract violation. The system carries the access its parameters declare, so it must be ordered, with `olyEngineOrderSystems`, against every system of its phase that conflicts with it.

### `olyEngineAddScriptSystem`

```c
uint32_t olyEngineAddScriptSystem(OlyEngine* engine, uint32_t phase, const char* name);
```

Registers a script system and returns its system id. The invoker receives that id with `OLY_SCRIPT_SYSTEM` once per system per step. The same rules about `phase` and about registering during `olyEngineFrame` apply. A script system is exclusive: it conflicts with every other system of its phase, so it must be ordered against each of them.

### `olyEngineOrderSystems`

```c
void olyEngineOrderSystems(OlyEngine* engine, uint32_t firstSystemId, uint32_t secondSystemId);
```

Makes `firstSystemId` run before `secondSystemId`: in the same phase, or in phases in that order. The constraint is checked when registration closes, at the first `olyEngineFrame`: a cycle of constraints, or two conflicting systems with no order between them, is a contract violation. Calling it after the first `olyEngineFrame` is a contract violation. A phase a plugin declares is not reachable from the C API: the four built-in phases are.

### `olyEngineSetWhilePaused`

```c
void olyEngineSetWhilePaused(OlyEngine* engine, uint32_t systemId, int32_t whilePaused);
```

Makes the system run only while the game is paused (non-zero), or removes that restriction (0).

### `olySystemSpawn`

```c
void olySystemSpawn(OlyEngine* engine, OlyEntity* out);
```

Records a spawn in the command buffer of the running system and writes the new entity's handle to `out`. The change applies at the end of the phase. Valid only inside a script system; outside it is a contract violation.

### `olySystemDestroy`

```c
void olySystemDestroy(OlyEngine* engine, uint32_t index, uint32_t generation);
```

Records a destroy for the end of the phase. Valid only inside a script system.

### `olySystemAdd`

```c
void olySystemAdd(OlyEngine* engine, uint32_t index, uint32_t generation, uint32_t componentId, void* value);
```

Records an add for the end of the phase. `value` holds `olyComponentSize(componentId)` bytes. Valid only inside a script system.

### `olySystemRemove`

```c
void olySystemRemove(OlyEngine* engine, uint32_t index, uint32_t generation, uint32_t componentId);
```

Records a remove for the end of the phase. Valid only inside a script system.

## Events

### `olyEngineEmit`

```c
void olyEngineEmit(OlyEngine* engine, uint32_t eventType, const void* value);
```

Copies the event, which has the size of its type, into the queue. Valid inside and outside `olyEngineFrame`. `eventType` is what `olyResolveEvent` returned; one outside the declared events is a contract violation. The engine dispatches emitted events in step 4 of the fixed step, batched by type.

### `olyEngineAddNativeHandler`

```c
uint32_t olyEngineAddNativeHandler(OlyEngine* engine, uint32_t eventType, const char* name);
```

Registers the C++ handler that `OLY_HANDLER` defined under `name` and returns its handler id. Returns `OLY_INVALID_HANDLER` if no native handler has that name, and `OLY_HANDLER_TYPE_MISMATCH` if the named handler is for another event type. Registering during `olyEngineFrame` is an error.

### `olyEngineAddScriptHandler`

```c
uint32_t olyEngineAddScriptHandler(OlyEngine* engine, uint32_t eventType, const char* name);
```

Registers a script handler and returns its handler id. The invoker receives that id with `OLY_SCRIPT_HANDLER` once per batch.

## Input

An action id is what `olyResolveAction` returned: an id per process, from 1, which is also the slot of the action in `olyEngineActionSnapshot`. `button` is a HID usage, with the usage page in the high 16 bits. All the calls below are valid inside and outside `olyEngineFrame`.

### `olyEngineBindButton`

```c
void olyEngineBindButton(OlyEngine* engine, uint32_t action, uint32_t button);
```

Binds a button to a button action. The call checks that the action is declared in this engine and its kind; otherwise it is a contract violation.

### `olyEngineBindAxis2d`

```c
void olyEngineBindAxis2d(OlyEngine* engine, uint32_t action, uint32_t up, uint32_t down, uint32_t left, uint32_t right);
```

Binds four buttons to an axis action. It checks that the action is declared and its kind like `olyEngineBindButton`.

### `olyEngineClearBindings`

```c
void olyEngineClearBindings(OlyEngine* engine, uint32_t action);
```

Removes every binding of the action. It checks only that the action is declared in this engine.

### `olyEngineIsBound`

```c
int32_t olyEngineIsBound(OlyEngine* engine, uint32_t button);
```

Returns 1 if some action binds the button and 0 otherwise.

### `olyEngineButtonDown`

```c
void olyEngineButtonDown(OlyEngine* engine, uint32_t button);
```

Reports a button press from the host. It enters the queue and becomes action state at the capture of the next step.

### `olyEngineButtonUp`

```c
void olyEngineButtonUp(OlyEngine* engine, uint32_t button);
```

Reports a button release from the host, with the same timing as `olyEngineButtonDown`.

### `olyEnginePointerMove`

```c
void olyEnginePointerMove(OlyEngine* engine, float x, float y);
```

Reports the pointer position from the host, with the same timing as `olyEngineButtonDown`.

### `olyEngineReleaseAll`

```c
void olyEngineReleaseAll(OlyEngine* engine);
```

Releases every held button, for a window that loses focus.

### `olyEngineActionSnapshot`

```c
const OlyActionState* olyEngineActionSnapshot(OlyEngine* engine);
```

Returns the address of one `OlyActionState` per action, in schema order. The engine owns the array. The address stays valid until `olyEngineDestroy`, because the engine declares every action at creation, so a client reads the actions straight from the heap.

## Schedule

### `olyEngineScheduleScriptTask`

```c
void olyEngineScheduleScriptTask(OlyEngine* engine, double delaySeconds, double intervalSeconds, uint32_t scriptId, OlyTaskHandle* out);
```

Schedules a script task on the game clock and writes its handle to `out`. With `intervalSeconds` 0 the task is an `after` that runs once after `delaySeconds`. With `intervalSeconds` above 0 it is an `every` whose first run is at `delaySeconds`. Valid inside and outside `olyEngineFrame`. The invoker receives `OLY_SCRIPT_TASK` on each run, with `eventCount` 1 on the last run of an `after`. It receives `OLY_SCRIPT_TASK_DISCARD` once if the task leaves the queue without its last run (cancellation or `olyEngineDestroy`). An invalid delay or interval is a contract violation of the `Scheduler`.

### `olyEngineCancelTask`

```c
int32_t olyEngineCancelTask(OlyEngine* engine, uint32_t slot, uint32_t generation);
```

Cancels the task. Returns 1 if the task was pending. Returns 0 if it already finished, was canceled or the handle belongs to an older task of the slot.

### `olyEngineIsTaskPending`

```c
int32_t olyEngineIsTaskPending(OlyEngine* engine, uint32_t slot, uint32_t generation);
```

Returns 1 if the task is pending and 0 otherwise.

### `olyEngineScopeTaskTo`

```c
int32_t olyEngineScopeTaskTo(OlyEngine* engine, uint32_t slot, uint32_t generation, uint32_t machine);
```

Cancels the task, with its discard, when `machine` (what `olyResolveMachine` returned) changes state or stops. Returns 1 if the task was pending, and 0 if it is not. The machine must be declared and active.

## States

A state belongs to a machine. `machine` is what `olyResolveMachine` returned and `state` the index that `olyResolveState` returned. `olyEngineCreate` declares the machines of the schema.

### `olyEngineRequestState`

```c
void olyEngineRequestState(OlyEngine* engine, uint32_t machine, uint32_t state);
```

Requests a switch of `machine` to `state`. The request is valid inside and outside `olyEngineFrame`, the last request to a machine wins and the switch happens in step 5. A machine the engine did not declare (`requestState: machine "<name>" is not declared in this Engine`) or a state out of range is a contract violation.

### `olyEngineState`

```c
uint32_t olyEngineState(OlyEngine* engine, uint32_t machine);
```

Returns the index of the current state of `machine`, or `OLY_NO_STATE` while the machine is not active: a root machine is active from the first `olyEngineFrame`, and a sub-machine is not active outside the state it is bound under.

### `olyEngineBindSubMachine`

```c
void olyEngineBindSubMachine(OlyEngine* engine, uint32_t child, uint32_t parentMachine, uint32_t parentState);
```

The machine `child` exists only while `parentMachine` is in `parentState`. Call it before the first frame; a machine bound under two parents, or machines bound in a cycle, stop the first `olyEngineFrame` ([Errors](errors.md)).

### `olyEngineSetSystemStates`

```c
void olyEngineSetSystemStates(OlyEngine* engine, uint32_t systemId, uint32_t machine, uint32_t stateMask);
```

Restricts the system to the states of `machine` whose bit is set in `stateMask`, one bit per state of that machine. A `stateMask` of 0 removes the restriction on that machine. The restrictions of several machines are ANDed. A bit of an undeclared state is a contract violation.

### `olyEngineSetHandlerStates`

```c
void olyEngineSetHandlerStates(OlyEngine* engine, uint32_t handlerId, uint32_t machine, uint32_t stateMask);
```

The same restriction for a handler.

### `olyEngineAddNativeStateHook`

```c
uint32_t olyEngineAddNativeStateHook(OlyEngine* engine, uint32_t when, uint32_t machine, uint32_t state, const char* name);
```

Registers the C++ hook that `OLY_STATE_HOOK` defined under `name`, to run when `state` of `machine` is entered (`when` is `OLY_STATE_ENTER`) or left (`OLY_STATE_EXIT`). Returns the hook id, or `OLY_INVALID_STATE_HOOK` if no hook has that name. Any other value of `when` is a contract violation.

### `olyEngineAddScriptStateHook`

```c
uint32_t olyEngineAddScriptStateHook(OlyEngine* engine, uint32_t when, uint32_t machine, uint32_t state, const char* name);
```

Registers a script hook and returns its hook id. The invoker receives `OLY_SCRIPT_STATE_HOOK` with that id and the index of the state of the same machine on the other side of the switch (`OLY_NO_STATE` on a start or a stop). The `when` rule is the same.

### `olyDirectSpawn`

```c
void olyDirectSpawn(OlyEngine* engine, OlyEntity* out);
```

Spawns an entity at once and writes its handle to `out`. The entity is born unscoped. Valid only inside a script handler, task or hook.

### `olyContextScopeTo`

```c
void olyContextScopeTo(OlyEngine* engine, uint32_t index, uint32_t generation, uint32_t machine);
```

Destroys the entity when `machine` changes state or stops. The machine must be declared and active. Inside a script system the change is deferred; inside a script handler, task or hook it is direct, and the entity must be alive.

## Types

| Type | What it is |
|---|---|
| `OlyWorld` | opaque; a world and a stack of iteration slots. Made by `olyWorldCreate`, or owned by an `OlyEngine` |
| `OlyEngine` | opaque; an `OlyWorld` and the `Engine` on top of it. Made by `olyEngineCreate` |
| `OlyQuery` | opaque; a query that belongs to its world. Never freed |
| `OlyIteration` | opaque; the slot of an open iteration, from `olyQueryBegin` to `olyQueryEnd` |
| `OlyEntity` | `struct { uint32_t index; uint32_t generation; }`, the handle of an entity |
| `OlyTaskHandle` | `struct { uint32_t slot; uint32_t generation; }`, the handle of a script task |
| `OlyActionState` | `struct { float x; float y; uint32_t flags; }`, the state of one action, 12 bytes. It mirrors `oly::input::ActionState`. `flags` holds the `OLY_ACTION_*` bits below |
| `OlyScriptInvoker` | `void (*)(void* userData, OlyEngine* engine, uint32_t kind, uint32_t id, const void* events, uint32_t eventCount)`, the function that runs script code ([The C API](../explanation/architecture/capi.md#the-script-invoker)) |

## Constants

| Constant | Value | Use |
|---|---|---|
| `OLY_ACTION_BUTTON` | `0u` | kind of a button action (`olyActionKind`) |
| `OLY_ACTION_AXIS2D` | `1u` | kind of a 2D axis action |
| `OLY_ACTION_POINTER` | `2u` | kind of a pointer action |
| `OLY_ACTION_PRESSED` | `1u` | bit of `OlyActionState.flags`: `pressed` of a button |
| `OLY_ACTION_HELD` | `2u` | bit: `held` of a button |
| `OLY_ACTION_RELEASED` | `4u` | bit: `released` of a button |
| `OLY_ACTION_VALID` | `8u` | bit: `valid` of a pointer, which has a position |
| `OLY_INVALID_SYSTEM` | `0xFFFFFFFFu` | returned by `olyEngineAddNativeSystem` for an unknown name |
| `OLY_INVALID_HANDLER` | `0xFFFFFFFFu` | returned by `olyEngineAddNativeHandler` for an unknown name |
| `OLY_HANDLER_TYPE_MISMATCH` | `0xFFFFFFFEu` | returned by `olyEngineAddNativeHandler` when the named handler is for another event type |
| `OLY_INVALID_STATE_HOOK` | `0xFFFFFFFFu` | returned by `olyEngineAddNativeStateHook` for an unknown name |
| `OLY_NO_STATE` | `0xFFFFFFFFu` | returned by `olyEngineState` while the machine is not active |
| `OLY_STATE_ENTER` | `0u` | `when` of a state hook: run on entering the state |
| `OLY_STATE_EXIT` | `1u` | `when` of a state hook: run on leaving the state |
| `OLY_SCRIPT_SYSTEM` | `0u` | `kind` of a script call: a system |
| `OLY_SCRIPT_HANDLER` | `1u` | `kind`: a handler batch |
| `OLY_SCRIPT_TASK` | `2u` | `kind`: a run of a task |
| `OLY_SCRIPT_TASK_DISCARD` | `3u` | `kind`: a task left the queue without its last run |
| `OLY_SCRIPT_STATE_HOOK` | `4u` | `kind`: a state hook |

## See also

- [The C API](../explanation/architecture/capi.md): how the C API is designed and how the invoker works.
- [Glossary](glossary.md): the C API function that matches each C++ call and each TypeScript call.
- [TypeScript client](typescript/README.md): the client that calls the C API in a web game.
- [Export your own C functions](../how-to/export-your-own-c-functions.md): add functions of your own next to these.

## Save and restore

The contract of `Engine::save` and `Engine::restore` ([Save and restore](../how-to/save-and-restore.md)).

### `olyEngineSave`

```c
uint32_t olyEngineSave(OlyEngine* engine);
const uint8_t* olyEngineSaveData(OlyEngine* engine);
```

`olyEngineSave` writes the save and returns its size in bytes; `olyEngineSaveData` points at those bytes. Both stay valid until the next `olyEngineSave` or `olyEngineDestroy`. Call it between frames: it stops with `OLY_ASSERT` inside a frame, with an event, a state request or a scheduled task pending, and on a `World` that holds a component without a stable id.

### `olyEngineRestore`

```c
int32_t olyEngineRestore(OlyEngine* engine, const uint8_t* bytes, uint32_t size);
```

Loads a save into an engine that has not run a frame and has no entity. Returns 1 when it was loaded and 0 when it was refused; a refused save changes nothing. It stops with `OLY_ASSERT` after the first frame, on a `World` that held an entity, and on a second restore.

### `olyEngineLoadRefusal`

```c
const char* olyEngineLoadRefusal(OlyEngine* engine);
```

The reason `olyEngineRestore` refused the save, or `""` when it was loaded. Valid until the next `olyEngineRestore` or `olyEngineDestroy`.

### `olyEngineLoadReportCount` and `olyEngineLoadReportItem`

```c
uint32_t olyEngineLoadReportCount(OlyEngine* engine, uint32_t list);
const char* olyEngineLoadReportItem(OlyEngine* engine, uint32_t list, uint32_t index);
```

The lists of the `LoadReport` of the last restore: 0 `droppedTypes`, 1 `droppedFields`, 2 `zeroedFields`, 3 `droppedMachines`, 4 `startedMachines`. Any other `list`, and an `index` at or above the count, stop with `OLY_ASSERT` (`list=<list> out of range (0..4)`). An item is NUL-terminated and valid until the next `olyEngineRestore`.
