# C API

[Reference](../README.md#reference) · Design: [The C API](../explanation/architecture/capi.md) · Names in each language: [Glossary](glossary.md)

The C API `oly*` is what a client in another language calls to reach the core. Include `oly/capi/c_api.h` for the world, the schema and reflection, and `oly/capi/engine_api.h` for the engine; both are valid C11 and C++20. This page lists every function, type and macro of the two headers.

A **contract violation** stops on `OLY_ASSERT` in a build with asserts on. In a build with asserts off the contract is not checked and a violation is undefined behaviour ([Errors](errors.md#c)), except the problems found when registration closes and a [restriction change](#olyenginesetsystemstates) that lets two unordered systems conflict, which leave [`olyEngineFrame`](#olyengineframe) as an exception. A call that says "unchecked" does not check its argument even with asserts on.

Every function carries the export mark `OLY_API`, left out of the signatures below. It is `EMSCRIPTEN_KEEPALIVE` on `web`, `__declspec(dllexport)` on Windows and `__attribute__((visibility("default")))` elsewhere. A game's own exported functions use it too ([Export your own C functions](../how-to/web/export-your-own-c-functions.md)).

- [World and schema](#world-and-schema)
- [Reflection](#reflection)
- [Entities and components](#entities-and-components)
- [Queries](#queries)
- [Engine and loop](#engine-and-loop)
- [Systems](#systems)
- [Events](#events)
- [Input](#input)
- [Schedule](#schedule)
- [States](#states)
- [Save and restore](#save-and-restore)
- [Types](#types)
- [Constants](#constants)

## World and schema

A client names a declaration of the schema by the [stable id](../../engine/schema/format/README.md#stable-ids) of its qualified name. The id crosses as two `uint32_t` halves, the low one first. Each resolve call returns `OLY_UNRESOLVED` when the module has no declaration with that id, so a client may import fewer namespaces than the module holds.

### `olyWorldCreate`

```c
OlyWorld* olyWorldCreate(void);
```

Creates a world with no engine on top of it, for a client that only needs the ECS. The caller owns it and ends it with `olyWorldDestroy`.

### `olyWorldDestroy`

```c
void olyWorldDestroy(OlyWorld* world);
```

Destroys a world made by `olyWorldCreate`. The world of an engine (`olyEngineWorld`) is never passed here: `olyEngineDestroy` ends that one.

### `olyWorldCheckInvariants`

```c
int32_t olyWorldCheckInvariants(OlyWorld* world, char* message, uint32_t capacity);
```

Checks the structural invariants of the world. Returns 1 when they hold, and leaves `message` unwritten. Returns 0 when one fails, with the reason truncated to `capacity - 1` bytes into `message` and NUL-terminated. With `capacity` 0, `message` is not written.

### `olyResolveComponent`

```c
uint32_t olyResolveComponent(uint32_t stableIdLow, uint32_t stableIdHigh);
```

Returns the `ComponentId` of the component or tag with that stable id, or `OLY_UNRESOLVED`. Every type of the schema is registered before the lookup.

### `olyResolveEvent`

```c
uint32_t olyResolveEvent(uint32_t stableIdLow, uint32_t stableIdHigh);
```

Returns the index of the event in the schema, or `OLY_UNRESOLVED`. The index is also the event type of the event in every engine `olyEngineCreate` makes (`olyEngineEmit`, `olyEngineAddNativeHandler`, `olyEngineAddScriptHandler`).

### `olyResolveAction`

```c
uint32_t olyResolveAction(uint32_t stableIdLow, uint32_t stableIdHigh);
```

Returns the `ActionId` of the action, or `OLY_UNRESOLVED`. The id is per process, from 1, and is not the position of the action in the schema. It is the slot of the action in `olyEngineActionSnapshot`.

### `olyResolveMachine`

```c
uint32_t olyResolveMachine(uint32_t stableIdLow, uint32_t stableIdHigh);
```

Returns the `MachineId` of the machine, per process, from 1, or `OLY_UNRESOLVED`. A machine is named by the stable id of `"<namespace>::<machine>"`.

### `olyResolveState`

```c
uint32_t olyResolveState(uint32_t stableIdLow, uint32_t stableIdHigh, uint32_t* machineOut);
```

Returns the index of the state in its machine and writes the `MachineId` of that machine to `machineOut`. A state is named by the stable id of `"<namespace>::<state>"`. Returns `OLY_UNRESOLVED` and leaves `machineOut` unchanged when no state has that id. `machineOut` is not checked for `NULL`.

### `olyMachineStateCount`

```c
uint32_t olyMachineStateCount(uint32_t machine);
```

Returns the number of states of `machine`, which is what `olyResolveMachine` returned. A machine id that the process has not resolved is a contract violation.

### `olyComponentSize`

```c
uint32_t olyComponentSize(uint32_t componentId);
```

Returns the size in bytes of a component, and 0 for a tag. `componentId` is unchecked.

### `olyComponentAlignment`

```c
uint32_t olyComponentAlignment(uint32_t componentId);
```

Returns the alignment in bytes of a component. `componentId` is unchecked.

### `olySchemaEventSize`

```c
uint32_t olySchemaEventSize(uint32_t eventIndex);
```

Returns the size in bytes of the event at `eventIndex`, which is what `olyResolveEvent` returned. `eventIndex` is unchecked.

### `olySchemaEventAlignment`

```c
uint32_t olySchemaEventAlignment(uint32_t eventIndex);
```

Returns the alignment in bytes of the event at `eventIndex`. `eventIndex` is unchecked.

### `olyActionKind`

```c
uint32_t olyActionKind(uint32_t action);
```

Returns the kind of an action: `OLY_ACTION_BUTTON`, `OLY_ACTION_AXIS2D` or `OLY_ACTION_POINTER`. `action` is what `olyResolveAction` returned; an id the process has not resolved is a contract violation.

## Reflection

The calls read `oly::app::reflectionTable()`, the reflection table of the game's schema ([Schema in C++](cpp/schema.md)), so a client reads the layout of any type of the schema. A type is named by its index: what `olyReflectionFind` returns, or any value below `olyReflectionCount()`. Every `index`, `field` and `value` argument is unchecked. A returned name is NUL-terminated and valid for the life of the module.

| Call | Returns |
|---|---|
| `uint32_t olyReflectionCount(void);` | the number of types in the table |
| `uint32_t olyReflectionFind(uint32_t stableIdLow, uint32_t stableIdHigh);` | the index of the type with that stable id, or `OLY_UNRESOLVED` |
| `const char* olyReflectionName(uint32_t index);` | the qualified name of the type |
| `uint32_t olyReflectionKind(uint32_t index);` | an `OLY_DESCRIPTOR_*` value |
| `uint32_t olyReflectionSize(uint32_t index);` | the size in bytes |
| `uint32_t olyReflectionAlignment(uint32_t index);` | the alignment in bytes |
| `uint32_t olyReflectionHasPadding(uint32_t index);` | 1 when the type has padding bytes, 0 otherwise: its fields fill less than its size, or a struct it holds has padding. Padding bytes are not data, so a client that copies or hashes a value by its bytes skips them |
| `uint32_t olyReflectionFieldCount(uint32_t index);` | the number of fields |
| `const char* olyReflectionFieldName(uint32_t index, uint32_t field);` | the name of the field; `field` is below `olyReflectionFieldCount(index)` |
| `void olyReflectionField(uint32_t index, uint32_t field, OlyFieldDescriptor* out);` | nothing; fills `out` with the field's `OlyFieldDescriptor` |
| `uint32_t olyReflectionEnumValueCount(uint32_t index);` | the number of values of an enum, 0 for any other kind |
| `const char* olyReflectionEnumValueName(uint32_t index, uint32_t value);` | the name of the value, in value order; `value` is below `olyReflectionEnumValueCount(index)` |

## Entities and components

A structural change (spawn, destroy, add, remove) with an iteration open on the world (`olyQueryBegin` without its `olyQueryEnd`) is a contract violation. Destroy, add and remove on a dead entity are contract violations. Every structural change invalidates the pointers that `olyComponentGet` returned; only the pair `(index, generation)` is a stable handle. [Changes and validity](contract/changes.md) states the rest of the contract: observers, implied components and what stays valid.

### `olyEntitySpawn`

```c
void olyEntitySpawn(OlyWorld* world, OlyEntity* out);
```

Creates an entity with no component and writes its handle to `out`.

### `olyEntityDestroy`

```c
void olyEntityDestroy(OlyWorld* world, uint32_t index, uint32_t generation);
```

Destroys the entity.

### `olyEntityIsAlive`

```c
int32_t olyEntityIsAlive(OlyWorld* world, uint32_t index, uint32_t generation);
```

Returns 1 if the handle names a living entity and 0 otherwise. It accepts any handle.

### `olyComponentAdd`

```c
void olyComponentAdd(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId, void* value);
```

Moves the value from `value`, which holds `olyComponentSize(componentId)` bytes, into the entity. If the entity already has the component, the call replaces its value. For a tag, `value` is ignored and may be `NULL`. `componentId` is unchecked.

### `olyComponentRemove`

```c
void olyComponentRemove(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId);
```

Removes the component from the entity. An entity without the component is left unchanged. Removing a component that another component of the entity implies is a contract violation. `componentId` is unchecked.

### `olyComponentHas`

```c
int32_t olyComponentHas(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId);
```

Returns 1 if the entity has the component and 0 otherwise. It returns 0 for a dead entity and for a component id that no type has.

### `olyComponentGet`

```c
void* olyComponentGet(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId);
```

Returns a pointer to the value of the component, owned by the world. Returns `NULL` if the entity is dead, the component is absent or the component is a tag. The pointer is valid until the next structural change. The call marks the component as changed, whether or not the caller writes through the pointer ([Change ticks](contract/changes.md#change-ticks)).

### `olyComponentGetConst`

```c
const void* olyComponentGetConst(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId);
```

The read-only form of `olyComponentGet`: the same pointer rules, but the call does not mark the component as changed. The caller must not write through the pointer. The TypeScript client uses it for `world.get`.

## Queries

### `olyQueryCreate`

```c
OlyQuery* olyQueryCreate(OlyWorld* world, const uint32_t* componentIds, uint32_t readCount, uint32_t writeCount, uint32_t withCount, uint32_t withoutCount);
```

Returns the query for a combination of components. `componentIds` holds the read, write, with and without ids, in that order, concatenated. The query belongs to the world, stays valid for its life and has no destroy call. The world caches queries by their combination: the same combination returns the same pointer. In the read and write lists, an unknown, repeated or tag component is a contract violation. The with and without lists are not checked.

### `olyQueryBegin`

```c
OlyIteration* olyQueryBegin(OlyWorld* world, OlyQuery* query, uint32_t* outBlockCount, const uintptr_t** outDescriptors);
```

Starts an iteration. `*outBlockCount` receives the number of blocks (non-empty tables), and `*outDescriptors` points to `blocks × (2 + readCount + writeCount)` values of `uintptr_t`. Each block is `[count, address of the entities, address of each column (read, then write)...]`. The descriptors stay valid until the `olyQueryEnd` of that iteration, even with nested iterations. Every `olyQueryBegin` needs an `olyQueryEnd`; until then, a structural change in the world is a contract violation. Iterations nest without a depth limit. The call marks the write columns of every block as changed; the read columns are not marked ([Change ticks](contract/changes.md#change-ticks)). The call does not check that `query` belongs to `world`.

### `olyQueryEnd`

```c
void olyQueryEnd(OlyWorld* world, OlyIteration* iteration);
```

Ends the innermost open iteration. Any other iteration, or a call with no iteration open, is a contract violation (`olyQueryEnd: iteration ended out of order`).

## Engine and loop

The contract of the loop, the pause and a hidden game is that of `oly::app::Engine`: [Loop](contract/loop.md).

### `olyEngineCreate`

```c
OlyEngine* olyEngineCreate(double fixedHz, uint32_t maxStepsPerFrame, uint32_t maxEventRounds, uint32_t threadCount,
                            uint32_t archetypeIdleCollections, int32_t pipelined);
```

Creates an engine with its own world, then calls the game's `oly::app::setUpGame`, which the build of the game generates ([CMake](cmake.md)): it declares the schema (events, actions and machines in schema order, and the reflection table) and installs the game's plugins. After it, the index of an event in the schema is its event type, the id of an action is what `olyResolveAction` returns, and every machine of the schema is declared. `fixedHz`, `maxStepsPerFrame` and `maxEventRounds` must be positive; otherwise it is a contract violation. `threadCount` is the number of threads that run the systems of a phase side by side, the calling thread included: 1 runs everything on the calling thread, and 0 is the number of cores the machine reports (1 when it reports none). A `web` build has no threads: it accepts only 0 and 1, 0 means 1 there, and any other value is a contract violation. The result of a frame never depends on `threadCount` ([Parallel systems](contract/parallel.md)). `archetypeIdleCollections` is the number of fixed steps an archetype stays empty before the world removes it; 0 never removes, and 60 is the default of `EngineConfig`. `pipelined` non-zero runs the fixed steps of a frame on a simulation thread while its render phases run ([The pipelined mode](cpp/engine-and-systems.md#the-pipelined-mode)); 0 is the sequential mode. A `web` build has no threads, so a non-zero value there is a contract violation. In the pipelined mode, a script system of `Render` is refused like any system that reaches the world, and the caller calls `olyEngineWaitForSimulation` before it reads or writes the world between two frames. The script invoker then runs the script systems, handlers, tasks and hooks of the steps on the engine's simulation thread, while the caller goes on after `olyEngineFrame` returns: a client runtime that runs on one thread only cannot use the mode. `olyEngineButtonDown`, `olyEngineButtonUp`, `olyEnginePointerMove` and `olyEngineReleaseAll` wait for the steps, so a host that reports input after every frame takes away the overlap. The caller owns the engine and ends it with `olyEngineDestroy`.

### `olyEngineWaitForSimulation`

```c
void olyEngineWaitForSimulation(OlyEngine* engine);
```

Returns when no fixed step runs. A pipelined engine owns its world on the simulation thread after `olyEngineFrame` returns: call this before any call that reads or writes the world, a resource, a component or a query, between two frames. It returns at once on an engine that is not pipelined, and it never throws: an exception that the steps threw reaches the next `olyEngineFrame` ([The pipelined mode](contract/loop.md#the-pipelined-mode)).

### `olyEngineDestroy`

```c
void olyEngineDestroy(OlyEngine* engine);
```

Destroys the engine, its plugins and its world. It first calls the invoker with `OLY_SCRIPT_TASK_DISCARD` for each pending script task, so the invoker and its `userData` must stay valid until then. During those calls the invoker must not call any `oly*` function on that engine.

### `olyEngineWorld`

```c
OlyWorld* olyEngineWorld(OlyEngine* engine);
```

Returns the world of the engine. The engine owns it: it stays valid until `olyEngineDestroy`, and it is never passed to `olyWorldDestroy`.

### `olyEngineSetScriptInvoker`

```c
void olyEngineSetScriptInvoker(OlyEngine* engine, OlyScriptInvoker invoker, void* userData);
```

Installs the one function that runs every script system, handler, task and state hook of this engine, and the pointer it receives as `userData`. A `NULL` `invoker` is a contract violation (`olyEngineSetScriptInvoker: null invoker`). The call is valid inside and outside `olyEngineFrame`, and the next script call uses the new invoker. A script call before the first `olyEngineSetScriptInvoker` on the engine is a contract violation that names the `kind` and the `id` (`script called with no invoker installed (olyEngineSetScriptInvoker) kind=<kind> id=<id>`). [`OlyScriptInvoker`](#olyscriptinvoker) lists what each call receives.

### `OlyScriptInvoker`

```c
typedef void (*OlyScriptInvoker)(void* userData, OlyEngine* engine, uint32_t kind, uint32_t id, const void* events, uint32_t eventCount);
```

The function that runs script code. `kind` says what to run and what `id`, `events` and `eventCount` hold:

| `kind` | `id` | `events` | `eventCount` |
|---|---|---|---|
| `OLY_SCRIPT_SYSTEM` | the system id from `olyEngineAddScriptSystem` | `NULL` | 0 |
| `OLY_SCRIPT_HANDLER` | the handler id from `olyEngineAddScriptHandler` | the batch: `eventCount` events, each with the layout of the event's struct | the number of events in the batch |
| `OLY_SCRIPT_TASK` | the `scriptId` given to `olyEngineScheduleScriptTask` | `NULL` | 1 on the last run of the task (the one run of an `after`), 0 on the others |
| `OLY_SCRIPT_TASK_DISCARD` | the `scriptId` of the task | `NULL` | 0 |
| `OLY_SCRIPT_STATE_HOOK` | the hook id from `olyEngineAddScriptStateHook` | `NULL` | the index of the state of the same machine on the other side of the switch: the state left, in an enter hook; the state entered, in an exit hook; `OLY_NO_STATE` when the machine starts or stops |

The engine calls the invoker on the thread that made the call it runs in: `olyEngineFrame` (systems, handlers, tasks, hooks and the discards of scoped tasks), `olyEngineCancelTask` and `olyEngineDestroy` (discards).

### `olyEngineFrame`

```c
void olyEngineFrame(OlyEngine* engine, double nowSeconds);
```

Runs one frame at the real time `nowSeconds`: the fixed steps that are due, then the `Extract` and `Render` phases ([Loop](contract/loop.md)). The first call closes registration, runs the `RebuildDerived` phase and starts the root machines; it runs no fixed step, and still runs `Extract` and `Render`. A `nowSeconds` lower than the previous one is a contract violation.

In a build with asserts off, a problem that [the first frame](contract/loop.md#the-first-frame) finds when it closes registration leaves this call as a C++ exception. So does a later [restriction change](#olyenginesetsystemstates) that lets two unordered systems conflict.

- On `native` it is a `std::runtime_error`, whose text has one line per problem. Every later call throws it again, until the restriction is corrected when a restriction change caused it, and `olyEngineDestroy` stays valid. A C++ caller catches it; with no C++ caller the process ends.
- On `web` the module is compiled without exception catching, so JavaScript catches a number, the address of the C++ exception, and the text is lost. A build with asserts on shows the text. The exception does not restore the WASM stack pointer, so each failed call loses stack, and after enough of them a later call, `olyEngineDestroy` included, fails with `memory access out of bounds`: after the first failure, stop calling `olyEngineFrame` and destroy the engine.

### `olyEngineSetHidden`

```c
void olyEngineSetHidden(OlyEngine* engine, int32_t hidden);
```

Tells the engine that the game is hidden (non-zero) or visible (0). Hiding releases every held button. [Loop](contract/loop.md) says what a hidden game does.

### `olyEnginePause`

```c
void olyEnginePause(OlyEngine* engine);
```

Pauses the game, from the next fixed step on.

### `olyEngineResume`

```c
void olyEngineResume(OlyEngine* engine);
```

Resumes the game, from the next fixed step on.

### `olyEngineIsPaused`

```c
int32_t olyEngineIsPaused(OlyEngine* engine);
```

Returns 1 while a pause is requested and 0 otherwise.

### `olyEngineTime`

```c
double olyEngineTime(OlyEngine* engine);
```

Returns the game time in seconds: the number of fixed steps run times `olyEngineFixedDeltaTime`. It does not advance in paused steps. Inside a system it is the start of the current step.

### `olyEngineFixedDeltaTime`

```c
double olyEngineFixedDeltaTime(OlyEngine* engine);
```

Returns the seconds of one fixed step, `1 / fixedHz`.

### `olyEngineInterpolation`

```c
double olyEngineInterpolation(OlyEngine* engine);
```

Returns how far the real time is between the last fixed step and the next one, from 0 up to below 1, as of the last `olyEngineFrame`.

## Systems

`phase` numbers a built-in phase: `0` `UpdateBefore`, `1` `Update`, `2` `UpdateAfter`, `3` `Render`, `4` `RebuildDerived`, `5` `Extract`. A phase a plugin declares has no number and is not reachable from the C API. Any other value is a contract violation (`<call>: phase=<phase> out of range (0..5)`). A script system takes the `World`, so it belongs in `Extract`, never in `Render`. A system name is unique in the engine, across native and script systems. Registering a system during `olyEngineFrame` or after the first `olyEngineFrame`, or with a name already registered, is a contract violation.

### `olyEngineAddNativeSystem`

```c
uint32_t olyEngineAddNativeSystem(OlyEngine* engine, uint32_t phase, const char* name);
```

Registers in `phase` the C++ system that `OLY_SYSTEM` defined under `name`, and returns its system id. Returns `OLY_INVALID_SYSTEM` if no native system has that name; `phase` is checked first. The system carries the access its parameters declare: it must be ordered, with `olyEngineOrderSystems` or `olyEngineOrderSystemByName`, against every system of its phase whose access conflicts with it ([Parallel systems](contract/parallel.md)).

### `olyEngineAddScriptSystem`

```c
uint32_t olyEngineAddScriptSystem(OlyEngine* engine, uint32_t phase, const char* name);
```

Registers a script system in `phase` and returns its system id. The invoker receives that id with `OLY_SCRIPT_SYSTEM` each time the system runs. A script system is exclusive: it conflicts with every other system of its phase, so it must be ordered against each of them, and it runs alone on the thread that calls `olyEngineFrame`.

A system of a render phase takes no parameter that reaches the `World` ([A render phase](cpp/engine-and-systems.md#a-render-phase)), and a script system takes it. In phase `3` (`Render`) this call returns an id, and the first `olyEngineFrame` always refuses the system (`frame: system "<name>" of phase "<P>" of the frame takes "<parameter>", which reaches the World; ...`). A script system draws in phase `5` (`Extract`).

### `olyEngineOrderSystems`

```c
void olyEngineOrderSystems(OlyEngine* engine, uint32_t firstSystemId, uint32_t secondSystemId);
```

Makes `firstSystemId` run before `secondSystemId`: in the same phase, or in phases in that order. A system id out of range, or a call after the first `olyEngineFrame`, is a contract violation. The constraints are checked when registration closes, at the first `olyEngineFrame`: a cycle, or two systems of a phase whose access conflicts and that no chain of constraints orders, is a contract violation.

### `olyEngineOrderSystemByName`

```c
void olyEngineOrderSystemByName(OlyEngine* engine, uint32_t systemId, int32_t before, const char* otherSystem);
```

Makes `systemId` run before the system named `otherSystem` (`before` is 1) or after it (`before` is 0): in the same phase, or in phases in that order. It orders a system against one whose id the client does not have, such as a plugin's: the page of each [plugin](plugins/README.md) lists the names of its systems. `otherSystem` may be registered after this call. The engine copies the name, so the string only has to live until the call returns.

A `NULL` `otherSystem` is a contract violation (`olyEngineOrderSystemByName system=<id>: null otherSystem`). A `systemId` out of range (`before/after: system=<id> out of range (<n> systems)`), or a call after the first `olyEngineFrame`, is a contract violation. A name that no system has is found when registration closes, at the first `olyEngineFrame`: `frame: constraint names system "<name>", which is not registered`.

### `olyEngineSetWhilePaused`

```c
void olyEngineSetWhilePaused(OlyEngine* engine, uint32_t systemId, int32_t whilePaused);
```

Makes a system of a fixed-step phase run only in paused steps (non-zero), or only in unpaused steps (0, the default). A system of `Render`, `Extract` or `RebuildDerived` is a contract violation. `systemId` is unchecked.

### `olySystemSpawn`

```c
void olySystemSpawn(OlyEngine* engine, OlyEntity* out);
```

Records a spawn in the commands of the running script system and writes the handle of the new entity to `out`. The entity becomes alive at the end of the phase. Outside a script system it is a contract violation (`olySystemSpawn: called outside a system`).

### `olySystemDestroy`

```c
void olySystemDestroy(OlyEngine* engine, uint32_t index, uint32_t generation);
```

Records a destroy for the end of the phase. Outside a script system it is a contract violation (`olySystemDestroy: called outside a system`).

### `olySystemAdd`

```c
void olySystemAdd(OlyEngine* engine, uint32_t index, uint32_t generation, uint32_t componentId, void* value);
```

Records an add for the end of the phase. The call moves the value out of `value`, which holds `olyComponentSize(componentId)` bytes; for a tag, `value` is ignored. Outside a script system it is a contract violation (`olySystemAdd: called outside a system`).

### `olySystemRemove`

```c
void olySystemRemove(OlyEngine* engine, uint32_t index, uint32_t generation, uint32_t componentId);
```

Records a remove for the end of the phase. Outside a script system it is a contract violation (`olySystemRemove: called outside a system`).

How recorded changes combine and when they apply is in [Changes and validity](contract/changes.md).

## Events

`eventType` is what `olyResolveEvent` returned. One at or above the number of declared events is a contract violation (`<call>: eventType=<eventType> out of range (0..<last>)`). Batches, rounds and handler order are in [Events](contract/events.md).

### `olyEngineEmit`

```c
void olyEngineEmit(OlyEngine* engine, uint32_t eventType, const void* value);
```

Copies the event, which has the size of its type, into the queue. Valid inside and outside `olyEngineFrame`. The engine dispatches the event after the phases of the fixed step, batched by type; an event emitted outside `olyEngineFrame` is dispatched in the next fixed step.

### `olyEngineAddNativeHandler`

```c
uint32_t olyEngineAddNativeHandler(OlyEngine* engine, uint32_t eventType, const char* name);
```

Registers the C++ handler that `OLY_HANDLER` defined under `name` and returns its handler id. Returns `OLY_INVALID_HANDLER` if no native handler has that name, and `OLY_HANDLER_TYPE_MISMATCH` if the named handler is for another event type. Registering during `olyEngineFrame` is a contract violation.

### `olyEngineAddScriptHandler`

```c
uint32_t olyEngineAddScriptHandler(OlyEngine* engine, uint32_t eventType, const char* name);
```

Registers a script handler and returns its handler id. The invoker receives that id with `OLY_SCRIPT_HANDLER` once per batch. Registering during `olyEngineFrame` is a contract violation.

## Input

`action` is what `olyResolveAction` returned. `olyEngineCreate` declares every action of the schema. `button` is a HID usage, with the usage page in the high 16 bits. All the calls below are valid inside and outside `olyEngineFrame`. When an action is true is in [Input](contract/input.md).

### `olyEngineBindButton`

```c
void olyEngineBindButton(OlyEngine* engine, uint32_t action, uint32_t button);
```

Binds a button to a button action. An action not declared in this engine (`olyEngineBindButton: action=<action> is not declared in this Engine`), or of another kind, is a contract violation.

### `olyEngineBindAxis2d`

```c
void olyEngineBindAxis2d(OlyEngine* engine, uint32_t action, uint32_t up, uint32_t down, uint32_t left, uint32_t right);
```

Binds four buttons to a 2D axis action. It checks the action like `olyEngineBindButton`.

### `olyEngineClearBindings`

```c
void olyEngineClearBindings(OlyEngine* engine, uint32_t action);
```

Removes every binding of the action. It checks only that the action is declared in this engine (`olyEngineClearBindings: action=<action> is not declared in this Engine`).

### `olyEngineIsBound`

```c
int32_t olyEngineIsBound(OlyEngine* engine, uint32_t button);
```

Returns 1 if some action binds the button and 0 otherwise.

### `olyEngineButtonDown`

```c
void olyEngineButtonDown(OlyEngine* engine, uint32_t button);
```

Reports a button press from the host. It enters the queue and becomes action state at the capture of the next fixed step.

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

Returns the address of one `OlyActionState` per `ActionId`, from 0 to the highest declared. A client reads the state of an action at slot `ActionId`; slot 0 and the slot of an undeclared action are all zero. The engine owns the array, and the address stays valid until `olyEngineDestroy`. The steps update it: on a pipelined engine, read it between two frames only after `olyEngineWaitForSimulation`.

## Schedule

The timing of `after` and `every`, cancellation and scope are in [Schedule](contract/schedule.md).

### `olyEngineScheduleScriptTask`

```c
void olyEngineScheduleScriptTask(OlyEngine* engine, double delaySeconds, double intervalSeconds, uint32_t scriptId, OlyTaskHandle* out);
```

Schedules a script task on the game clock and writes its handle to `out`. With `intervalSeconds` 0 the task is an `after` that runs once, `delaySeconds` from now on the game clock. With `intervalSeconds` above 0 it is an `every` whose first run is `delaySeconds` from now. Valid inside and outside `olyEngineFrame`. The invoker receives `OLY_SCRIPT_TASK` with `scriptId` on each run. It receives `OLY_SCRIPT_TASK_DISCARD` once if the task leaves the queue without its last run (cancellation, a scope that ends, or `olyEngineDestroy`). A negative or non-finite delay or interval is a contract violation.

### `olyEngineCancelTask`

```c
int32_t olyEngineCancelTask(OlyEngine* engine, uint32_t slot, uint32_t generation);
```

Cancels the task and, before it returns, calls the invoker with `OLY_SCRIPT_TASK_DISCARD`. Returns 1 if the task was pending. Returns 0 if it already finished, was canceled, or the handle belongs to an older task of the slot, and for the slot `0xFFFFFFFFu`. Any other slot that no task ever used is a contract violation.

### `olyEngineIsTaskPending`

```c
int32_t olyEngineIsTaskPending(OlyEngine* engine, uint32_t slot, uint32_t generation);
```

Returns 1 if the task is pending and 0 otherwise. It checks the slot like `olyEngineCancelTask`.

### `olyEngineScopeTaskTo`

```c
int32_t olyEngineScopeTaskTo(OlyEngine* engine, uint32_t slot, uint32_t generation, uint32_t machine);
```

Scopes the task to `machine`, which is what `olyResolveMachine` returned: when the machine changes state or stops, the task is canceled with its discard. Returns 1 if the task was pending, and 0 if it is not. A machine that is not declared or not active is a contract violation.

## States

`machine` is what `olyResolveMachine` returned and `state` the index that `olyResolveState` returned. `olyEngineCreate` declares every machine of the schema. A machine the engine did not declare, or a state index out of range for its machine, is a contract violation in every call below. When a change applies, scope and clean-up are in [States](contract/states.md).

### `olyEngineRequestState`

```c
void olyEngineRequestState(OlyEngine* engine, uint32_t machine, uint32_t state);
```

Requests a switch of `machine` to `state`. Valid inside and outside `olyEngineFrame`. The last request to a machine before the state change of a fixed step wins, and the switch happens there, after the events of the step.

### `olyEngineState`

```c
uint32_t olyEngineState(OlyEngine* engine, uint32_t machine);
```

Returns the index of the current state of `machine`, or `OLY_NO_STATE` while the machine is not active. A root machine is active from the first `olyEngineFrame`, or from `olyEngineRestore` for a machine the save holds. A sub-machine is not active outside the state it is bound under. Inside a state hook it returns the hook's side: the state left in an exit hook, the state entered in an enter hook.

### `olyEngineBindSubMachine`

```c
void olyEngineBindSubMachine(OlyEngine* engine, uint32_t child, uint32_t parentMachine, uint32_t parentState);
```

Makes the machine `child` exist only while `parentMachine` is in `parentState`. A machine may be bound under several states of one parent. A call after the first `olyEngineFrame` is a contract violation. A machine bound under two parents, or machines bound in a cycle, stop the first `olyEngineFrame` ([Errors](errors.md#c)).

### `olyEngineSetSystemStates`

```c
void olyEngineSetSystemStates(OlyEngine* engine, uint32_t systemId, uint32_t machine, uint32_t stateMask);
```

Restricts the system to the states of `machine` whose bit is set in `stateMask`, one bit per state of that machine, in every phase. A `stateMask` of 0 removes the restriction on that machine. The restrictions on several machines are ANDed, and a restricted system does not run while its machine has no active state. A call during `olyEngineFrame`, a system id out of range, or a bit of a state that the machine does not declare is a contract violation. A change after the first `olyEngineFrame` that lets two unordered systems [kept apart by their states](contract/parallel.md#conflicts) run in one state stops the next `olyEngineFrame`, until the restriction is corrected. On `web` it is terminal: do not call [`olyEngineFrame`](#olyengineframe) again.

### `olyEngineSetHandlerStates`

```c
void olyEngineSetHandlerStates(OlyEngine* engine, uint32_t handlerId, uint32_t machine, uint32_t stateMask);
```

The same restriction for a handler, with the same checks on the handler id.

### `olyEngineAddNativeStateHook`

```c
uint32_t olyEngineAddNativeStateHook(OlyEngine* engine, uint32_t when, uint32_t machine, uint32_t state, const char* name);
```

Registers the C++ hook that `OLY_STATE_HOOK` defined under `name`, to run when `state` of `machine` is entered (`when` is `OLY_STATE_ENTER`) or left (`OLY_STATE_EXIT`). Returns the hook id, or `OLY_INVALID_STATE_HOOK` if no hook has that name. Any other value of `when` (`olyEngineAddNativeStateHook: invalid when=<when>`), or a call during `olyEngineFrame`, is a contract violation. Enter and exit hooks share one sequence of ids.

### `olyEngineAddScriptStateHook`

```c
uint32_t olyEngineAddScriptStateHook(OlyEngine* engine, uint32_t when, uint32_t machine, uint32_t state, const char* name);
```

Registers a script hook and returns its hook id. The invoker receives `OLY_SCRIPT_STATE_HOOK` with that id ([`OlyScriptInvoker`](#olyscriptinvoker)). The rules on `when` and on registering during `olyEngineFrame` are those of `olyEngineAddNativeStateHook`.

### `olyDirectSpawn`

```c
void olyDirectSpawn(OlyEngine* engine, OlyEntity* out);
```

Spawns an entity at once and writes its handle to `out`. The entity is born unscoped. Valid only inside a script handler, task or hook; elsewhere it is a contract violation (`olyDirectSpawn: called outside a handler, task or hook`).

### `olyContextScopeTo`

```c
void olyContextScopeTo(OlyEngine* engine, uint32_t index, uint32_t generation, uint32_t machine);
```

Destroys the entity when `machine` changes state or stops. The machine must be declared and active. Inside a script system the change is deferred to the end of the phase; inside a script handler, task or hook it is direct, and the entity must be alive. Outside all of them it is a contract violation (`olyContextScopeTo: called outside a system, handler, task or hook`).

## Save and restore

The calls of `Engine::save` and `Engine::restore`. What a save holds and when the calls are valid is in [Save and restore](contract/save-and-restore.md).

### `olyEngineSave`

```c
uint32_t olyEngineSave(OlyEngine* engine);
```

Writes the save and returns its size in bytes. A call inside a frame, with an event, a state request or a scheduled task pending, or on a world that holds a component that is not a type of the schema, is a contract violation.

### `olyEngineSaveData`

```c
const uint8_t* olyEngineSaveData(OlyEngine* engine);
```

Points at the bytes of the last `olyEngineSave`. The bytes and the size stay valid until the next `olyEngineSave` or `olyEngineDestroy`.

### `olyEngineRestore`

```c
int32_t olyEngineRestore(OlyEngine* engine, const uint8_t* bytes, uint32_t size);
```

Loads a save of `size` bytes into an engine that has not run a frame, on a world that never held an entity. Returns 1 when the save was loaded and 0 when it was refused; a refused save leaves the engine and the world unchanged. A call after the first `olyEngineFrame`, on a world that held an entity, or a second restore of the same engine is a contract violation.

### `olyEngineLoadRefusal`

```c
const char* olyEngineLoadRefusal(OlyEngine* engine);
```

Returns why the last `olyEngineRestore` refused the save, or `""` when it was loaded or when no restore ran. Valid until the next `olyEngineRestore` or `olyEngineDestroy`.

### `olyEngineLoadReportCount`

```c
uint32_t olyEngineLoadReportCount(OlyEngine* engine, uint32_t list);
```

Returns the number of items in one list of the load report of the last restore:

| `list` | Holds |
|---|---|
| 0 | `droppedTypes`: qualified names of saved types the build does not know |
| 1 | `droppedFields`: `"<type>.<field>"` saved and absent now |
| 2 | `zeroedFields`: `"<type>.<field>"` absent from the save, zero (or the null entity) now |
| 3 | `droppedMachines`: saved machines the build does not know |
| 4 | `startedMachines`: machines the save lacks, which start in their first state |

Any other `list` is a contract violation (`olyEngineLoadReportCount: list=<list> out of range (0..4)`).

### `olyEngineLoadReportItem`

```c
const char* olyEngineLoadReportItem(OlyEngine* engine, uint32_t list, uint32_t index);
```

Returns one item of a list of the load report, NUL-terminated and valid until the next `olyEngineRestore` or `olyEngineDestroy`. A `list` out of range, or an `index` at or above the count, is a contract violation.

## Types

| Type | What it is |
|---|---|
| `OlyWorld` | opaque; a world and a stack of iteration slots. Made by `olyWorldCreate`, or owned by an `OlyEngine` |
| `OlyEngine` | opaque; an `OlyWorld` and the `Engine` on top of it. Made by `olyEngineCreate` |
| `OlyQuery` | opaque; a query that belongs to its world. Never freed |
| `OlyIteration` | opaque; the slot of an open iteration, from `olyQueryBegin` to `olyQueryEnd` |
| `OlyEntity` | `struct { uint32_t index; uint32_t generation; }`, the handle of an entity, with the layout of `oly::ecs::Entity` |
| `OlyTaskHandle` | `struct { uint32_t slot; uint32_t generation; }`, the handle of a script task |
| `OlyActionState` | `struct { float x; float y; uint32_t flags; }`, the state of one action, 12 bytes, with the layout of `oly::input::ActionState`. `flags` holds the `OLY_ACTION_PRESSED`, `HELD`, `RELEASED` and `VALID` bits |
| `OlyFieldDescriptor` | `struct { uint32_t type; uint32_t offset; uint32_t arrayLength; uint32_t typeIdLow; uint32_t typeIdHigh; }`, one field of a reflected type: `type` is an `OLY_FIELD_*` value, `offset` is in bytes, `arrayLength` is 0 when the field is not an array, and `typeIdLow` / `typeIdHigh` are the stable id of the struct or enum of the field or of its elements, or of the asset of a handle field, 0 otherwise |
| `OlyScriptInvoker` | the function that runs script code: [`OlyScriptInvoker`](#olyscriptinvoker) |

## Constants

| Constant | Value | Use |
|---|---|---|
| `OLY_UNRESOLVED` | `0xFFFFFFFFu` | returned by the resolve calls and `olyReflectionFind` for an unknown stable id |
| `OLY_ACTION_BUTTON` | `0u` | kind of a button action (`olyActionKind`) |
| `OLY_ACTION_AXIS2D` | `1u` | kind of a 2D axis action |
| `OLY_ACTION_POINTER` | `2u` | kind of a pointer action |
| `OLY_ACTION_PRESSED` | `1u` | bit of `OlyActionState.flags`: `pressed` of a button |
| `OLY_ACTION_HELD` | `2u` | bit: `held` of a button |
| `OLY_ACTION_RELEASED` | `4u` | bit: `released` of a button |
| `OLY_ACTION_VALID` | `8u` | bit: `valid` of a pointer, which has a position |
| `OLY_DESCRIPTOR_COMPONENT` | `0u` | kind of a reflected type (`olyReflectionKind`): a component |
| `OLY_DESCRIPTOR_TAG` | `1u` | a tag |
| `OLY_DESCRIPTOR_EVENT` | `2u` | an event |
| `OLY_DESCRIPTOR_STRUCT` | `3u` | a struct |
| `OLY_DESCRIPTOR_ENUM` | `4u` | an enum |
| `OLY_DESCRIPTOR_RESOURCE` | `5u` | a resource |
| `OLY_DESCRIPTOR_ASSET` | `6u` | an asset: size 0, no fields; the game writes its type |
| `OLY_FIELD_F32` | `0u` | `type` of an `OlyFieldDescriptor`: `float` |
| `OLY_FIELD_F64` | `1u` | `double` |
| `OLY_FIELD_I8` | `2u` | `int8_t` |
| `OLY_FIELD_U8` | `3u` | `uint8_t` |
| `OLY_FIELD_I16` | `4u` | `int16_t` |
| `OLY_FIELD_U16` | `5u` | `uint16_t` |
| `OLY_FIELD_I32` | `6u` | `int32_t` |
| `OLY_FIELD_U32` | `7u` | `uint32_t` |
| `OLY_FIELD_I64` | `8u` | `int64_t` |
| `OLY_FIELD_U64` | `9u` | `uint64_t` |
| `OLY_FIELD_ENTITY` | `10u` | an entity handle |
| `OLY_FIELD_STRUCT` | `11u` | a struct of the schema, named by `typeIdLow` / `typeIdHigh` |
| `OLY_FIELD_ENUM` | `12u` | an enum of the schema, named by `typeIdLow` / `typeIdHigh` |
| `OLY_FIELD_HANDLE` | `13u` | an asset handle (8 bytes, alignment 4), its asset named by `typeIdLow` / `typeIdHigh`; no C API call reads or writes it |
| `OLY_INVALID_SYSTEM` | `0xFFFFFFFFu` | returned by `olyEngineAddNativeSystem` for an unknown name |
| `OLY_INVALID_HANDLER` | `0xFFFFFFFFu` | returned by `olyEngineAddNativeHandler` for an unknown name |
| `OLY_HANDLER_TYPE_MISMATCH` | `0xFFFFFFFEu` | returned by `olyEngineAddNativeHandler` when the named handler is for another event type |
| `OLY_INVALID_STATE_HOOK` | `0xFFFFFFFFu` | returned by `olyEngineAddNativeStateHook` for an unknown name |
| `OLY_NO_STATE` | `0xFFFFFFFFu` | returned by `olyEngineState` while the machine is not active; `eventCount` of a state hook on a start or a stop |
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
- [Export your own C functions](../how-to/web/export-your-own-c-functions.md): add functions of your own next to these.
