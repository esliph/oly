# Glossary

[Reference](../README.md#reference)

The names of the docs and of the code. One concept has one name, the same in C++, in the C API and in TypeScript. A cell with `—` means the concept has no form in that language.

## The world and entities

| Term: meaning | C++ (`oly::ecs`, `oly::app`) | C API | TypeScript (`@oly/core`) |
|---|---|---|---|
| world: the store of entities, components and resources | `World` | `OlyWorld`, `olyWorldCreate`, `olyEngineWorld` | `World` |
| entity: a handle of an index and a generation | `Entity` | two `uint32_t` (index, generation) | `Entity` |
| spawn: create an entity | `World::spawn()`, `spawn(components...)`, `CommandBuffer::spawn()` | `olyEntitySpawn`, `olyDirectSpawn` | `World.spawn` |
| destroy / alive | `destroy`, `isAlive` | `olyEntityDestroy`, `olyEntityIsAlive` | `destroy`, `isAlive` |
| component: data an entity holds, one value per type | the generated `struct Name { ... }` | `olyComponentAdd`, `olyComponentRemove`, `olyComponentHas` | `add`, `remove`, `has` |
| tag: a component with no fields | the generated empty `struct Name {}` | the same calls, with no value | `with`, `without` in a query |
| get: read a component the entity has / might have | `get` → `T&` / `tryGet` → `T*` | `olyComponentGet` | `get` → a copy |
| resource: one value per type, owned by the `World` | `World::insertResource<T>`, `resource<T>`, `tryResource<T>` | — | — |
| archetype: the set of component types that entities share, stored as one table | — (`checkInvariants`, `WorldImage`) | — | — |
| structural change: spawn, destroy, add or remove; it moves an entity between archetypes | `spawn`, `destroy`, `add`, `remove` | — | — |
| direct change: a structural change applied at the call | `World::spawn/destroy/add/remove`, `DirectContext` | `olyEntitySpawn`, `olyDirectSpawn` | `World.spawn/destroy/add/remove` |
| deferred change: a structural change recorded and applied at the flush of the phase | `Commands::spawn/destroy/add/remove`, `CommandBuffer` | `olySystemSpawn/Destroy/Add/Remove` | `context.spawn/destroy/add/remove` |
| flush: the point at the end of a phase where its deferred changes apply | — | — | — |
| net change: the change a flush applies to one entity, after its commands combine | — | — | — |
| observer: code that runs when an entity gains (on add) or loses (on remove) a component | `World::onAdd<T>`, `onRemove<T>`, `observeById`, `removeObserver`; `ObserverContext` | — | — |
| implied component: added with the component that implies it, removed with its last implier | `World::imply<T, Implied>()` | — | — |
| by id: the variant of a call that names a component by `ComponentId` instead of by type | the `ById` suffix: `addById`, `removeById`, `hasById`, `getById`, `tryGetById` | every call | — |
| change tick: the 64-bit tick a row keeps per data component, set when the row enters a table or a mutable access marks it; `Changed<T>` compares it with the tick of a system's last run | `World::changeTick`, `changeTickOf<T>`, `Tick`, `ChangeTicks` | — | — |
| `WorldImage`: the `World`'s storage as views (allocator, archetypes in ascending id, entities and column blocks) | `World::image()`, `World::restore(image)` | — | — |

## Queries

| Term: meaning | C++ | C API | TypeScript |
|---|---|---|---|
| query: the entities that have a set of components, with filters | `World::query<Ts...>()`; in a system, the parameter `Query<Ts...>` | `olyQueryCreate`, `olyQueryBegin`, `olyQueryEnd` | `World.query`, `context.query` |
| filter: a condition on tags or components that selects rows and gives no access | `With<Ts...>`, `Without<Ts...>`, `Changed<T>` | — | `with`, `without` |
| block: the rows of one archetype that a query visits together | `eachBlock` (spans per column) | `olyQueryBegin` | `eachBlock`, `Block` |
| single: the only row of a query (exactly one / at most one) | `single()` → tuple / `trySingle()` → `optional` | — | `single()` / `trySingle()` → `SingleRow` |
| lookup: access by entity to one component type, from a system | `Lookup<T>`: `get`, `tryGet`, `has` | — | — |
| parallel query: a query whose rows are cut into blocks of `ParallelBlockRows` rows that run on the threads of the pool | `Query::eachParallel`, `eachBlockParallel` | — | — |
| parallel block: at most `ParallelBlockRows` rows of one table; the unit a thread of the pool takes in a parallel query | `ParallelBlockRows` | — | — |
| block context: what one block of a parallel query sees: its entities, its deferred changes, its events and its output | `BlockContext<Output>`, `BlockCommands` | — | — |
| block output: the values the blocks of a parallel query output, in block order | `BlockOutputs<Output>`, `BlockContext::output` | — | — |
| field view: the object a block gives per field, to read or write that field of every row | — | — | `Block.read`, `Block.write`: `get`, `set`, `raw()` |

## The engine and the loop

| Term: meaning | C++ | C API | TypeScript |
|---|---|---|---|
| engine: the loop, the systems, the events, the schedule and the states over one `World` | `Engine`, `EngineConfig` | `OlyEngine`, `olyEngineCreate` | `Engine`, `Runtime.createEngine` |
| frame: one call that advances the game clock and runs the fixed steps that are due, then the frame phases | `Engine::frame(nowSeconds)` | `olyEngineFrame` | `Engine.frame` |
| fixed step: one advance of the game clock by `1 / fixedHz` | `EngineConfig::fixedHz`, `maxStepsPerFrame` | the arguments of `olyEngineCreate` | `EngineConfig.fixedHz` |
| hidden: while hidden, `frame` runs no step and no phase; hiding releases every button, and each change restarts the clock | `setHidden` | `olyEngineSetHidden` | `setHidden` |
| pause / resume | `Engine::pause`, `resume`, `paused`; `PauseRequest` | `olyEnginePause`, `olyEngineResume`, `olyEngineIsPaused` | `pause`, `resume`, `paused` |
| phase: a group of systems that runs together and ends with one flush; the built-ins are `UpdateBefore`, `Update`, `UpdateAfter`, `Render`, `RebuildDerived` and `Extract` | `Engine::addPhase<P>(schedule)`, `phase<P>()`, `PhaseId`, `phaseId<P>()` | the built-ins by number, `0` to `5` | `Phase` |
| schedule of a phase: when a phase runs (`FixedStep`: each fixed step; `Extraction`: once per frame, after the steps; `Frame`: once per frame, after the extraction; `Rebuild`: once, on the first frame) | `FixedStep`, `Frame`, `Rebuild`, `Extraction` | — | — |
| rebuild phase: the phase that builds derived state from the saved state, once, on the first frame, before the root machines start | `RebuildDerived`, schedule `Rebuild` | phase `4` | `Phase.RebuildDerived` |
| thread count: the threads that run the systems of a phase side by side, the calling one included; `0` is the machine's cores | `EngineConfig::threadCount`, `Engine::threadCount()` | the `threadCount` argument of `olyEngineCreate` | — |
| job pool: the `threadCount − 1` worker threads that run jobs; the calling thread is the remaining one and always takes part | — | — | — |
| pipelined mode (pipeline): the frame runs the fixed steps of its time on a simulation thread while its render phases run on the calling thread; the screen shows the state after the steps of the previous frame | `EngineConfig::pipelined`, `Engine::waitForSimulation`, `frameTiming` | `olyEngineCreate` (`pipelined`), `olyEngineWaitForSimulation` | — |
| synchronization point: the moment of a pipelined frame when no step runs: the extraction, the swap and the copies that the render phases read | `Engine::frame` | `olyEngineFrame` | — |
| extraction phase: a phase of the `Extraction` schedule; the built-in one is `Extract`. It runs once per frame, after the steps and before the render phases, and fills the snapshots | `Extract`, `Extraction`, `ScheduleKind::Extraction` | phase `5` | `Phase.Extract` |
| render phase: a phase of the `Frame` schedule, such as `Render`; it reads snapshots and frame resources, and never the `World` | `Render`, `Frame` | phase `3` | `Phase.Render` |
| snapshot: two instances of a type the engine owns, the front that render phases read and the back that an extraction phase fills; they swap after the extraction phases of each frame | `Engine::addSnapshot`, `ExtractInto<T>`, `Extracted<T>` | — | — |
| frame resource: an object of the engine's frame side, outside the `World`, that only extraction and render phases reach | `Engine::insertFrameResource`, `frameResource`, `tryFrameResource`; `FrameRes<T>` | — | — |
| stage: one numbered part of a fixed step: input capture, due tasks, phases, event dispatch, state changes | — | — | — |
| recovery: what the next `frame` does after an exception left the previous frame unfinished | `Engine::inFrame()` | — | — |
| interrupted frame: a frame that an exception ended; until the next `frame`, registrations throw | — | — | `ContractError` |
| contract error: a call the engine refuses; C++ stops on `OLY_ASSERT` in debug builds, TypeScript throws | `OLY_ASSERT` | — | `ContractError` |
| frame record: the timing records of every fixed step and frame phase of one frame | `Engine::lastFrameRecord`; `FrameRecord`, `StepTiming` | — | — |
| system timing: the time each system and each flush took in the last frame | `Engine::setTimingEnabled`, `systemTimings`, `flushTimings`, `blockTimings`; `SystemTiming`, `FlushTiming`, `BlockTiming` | — | — |

## Systems

| Term: meaning | C++ | C API | TypeScript |
|---|---|---|---|
| system: a function the engine runs in a phase | `Engine::addSystem<&f>(phase, name)`, `OLY_SYSTEM(name);` | `olyEngineAddNativeSystem` (by name), `olyEngineAddScriptSystem` | `addSystem`, `addNativeSystem` |
| native system: a C++ system registered by name with `OLY_SYSTEM`, which a client adds by that name | `OLY_SYSTEM(name);` | `olyEngineAddNativeSystem` | `addNativeSystem` |
| script system: a system written in the client's language | — | `olyEngineAddScriptSystem` | `addSystem` |
| system parameter: an argument of a system function that the engine fills in and that declares an access | `Query`, `Lookup`, `Res`, `Commands`, `Events`, `Tasks`, `StateRequest`, `const StepInfo&`, `const SystemInfo&`, `ecs::World&` | — | — |
| declared access: the components and resources a system reads and writes, as its parameters declare them | `Access` | a native system's own; a script system is exclusive | — |
| conflict: two systems of one phase that touch one component or resource, at least one writing, or of which one is exclusive; a constraint must order them | `Conflict` | — | — |
| exclusive system: a system that takes `ecs::World&`; it conflicts with every system of its phase | `ecs::World&` parameter | every script system | every script system |
| runs alone: a system that takes `Commands`, `Tasks` or `ecs::World&`; it runs with no other system of its phase at the same time, on the calling thread | `Commands`, `Tasks`, `ecs::World&` parameters | every script system | every script system |
| dispatch order: the order in which the systems of a phase are started and their deferred changes joined | — | — | — |
| segment: the systems of a phase's dispatch order between two systems that run alone; a segment of several systems runs as one job | — | — | — |
| constraint: one `before` or `after` that orders two phases, sets, functions or systems; systems with no path of constraints run in name order | `PhaseBuilder`, `SetBuilder`, `SystemBuilder::before/after`, `Engine::orderSystems` | `olyEngineOrderSystems`, `olyEngineOrderSystemByName` | `SystemRegistration.before` / `after` |
| system set: a type that groups systems, so one constraint names them all | `Engine::set<S>()`, `SystemBuilder::inSet<S>()` | — | — |
| `StepInfo`, `SystemInfo`: the clock, states and pause at the start of the phase; the system's name and id | `StepInfo`, `SystemInfo` | — | — |
| engine control: the request to change state or to pause from a system | `StateRequest<M>`, `Res<PauseRequest>` | — | — |
| while paused: a system that also runs while the engine is paused | `SystemBuilder::whilePaused`, `Engine::setWhilePaused` | `olyEngineSetWhilePaused` | `SystemRegistration.whilePaused()` |
| context: the object a handler, a task or a state hook receives | `HandlerContext`, `TaskContext`, `StateContext` (`DirectContext`, `EngineContext`) | — | `SystemContext`, `HandlerContext`, `TaskContext`, `StateContext` |

## Events

| Term: meaning | C++ | C API | TypeScript |
|---|---|---|---|
| event: a value emitted in a step and delivered to the handlers of its type | `event Name { ... }` in the `.oly`; `Engine::declareEvent<T>(name)` | the schema's events | `event Name { ... }` in the `.oly`; `EventType` |
| emit | `Engine::emit`, `Events<T>::emit`, `HandlerContext::emit`, `BlockContext::emit` | `olyEngineEmit` | `context.emit` |
| handler: a function that receives the batch of one event type in one round | `Engine::on<T>(name, function)`, `OLY_HANDLER(name, EventType)` | `olyEngineAddScriptHandler`, `olyEngineAddNativeHandler` | `Engine.on`, `addNativeHandler` |
| batch: the events of one type that one round delivers to a handler | `HandlerContext` | — | `EventBatch` |
| round: one delivery of every pending batch; events a handler emits go to the next round, up to `maxEventRounds` | `EngineConfig::maxEventRounds` | the argument of `olyEngineCreate` | `EngineConfig.maxEventRounds` |

## Input

| Term: meaning | C++ (`oly::input`) | C API | TypeScript |
|---|---|---|---|
| action: a named input of a kind (`button`, `axis2d` or `pointer`) that the game reads instead of a key | `action name: kind` in the `.oly`; `ActionMap` | the schema's actions | `action name: kind` in the `.oly` |
| bind: tie an action to physical buttons | `ActionMap::bind`, `clearBindings`, `isBound` | `olyEngineBindButton`, `olyEngineBindAxis2d`, `olyEngineClearBindings`, `olyEngineIsBound` | `engine.actions.bind`, `clearBindings`, `isBound` |
| deliver input: what a host passes to the action map | `buttonDown`, `buttonUp`, `pointerMove`, `releaseAll` | `olyEngineButtonDown`, `olyEngineButtonUp`, `olyEnginePointerMove`, `olyEngineReleaseAll` | `engine.actions.buttonDown`, `buttonUp`, `pointerMove`, `releaseAll` |
| read an action in a step | `ActionMap::button`, `axis2d`, `pointer`; `Res<const ActionMap>` in a system | `olyEngineActionSnapshot` | `context.actions.button`, `axis2d`, `pointer` |
| physical button: a key or mouse button, named by its W3C code | `Key`, `MouseButton`, `PhysicalButton` | a HID usage, page in the high 16 bits | `KeyboardEvent.code` names, `ButtonName` |

## Schedule

| Term: meaning | C++ | C API | TypeScript |
|---|---|---|---|
| task: a function that runs once after a delay, or every interval, on the game clock | `Scheduler::after`, `every` (`engine.schedule()`, `context.schedule()`), `Tasks` | `olyEngineScheduleScriptTask` | `schedule.after`, `every` |
| cancel / pending | `Scheduler::cancel`, `isPending` | `olyEngineCancelTask`, `olyEngineIsTaskPending` | `schedule.cancel`, `isPending` |
| task handle | `TaskHandle` | slot and generation | `TaskHandle` |

## States

| Term: meaning | C++ | C API | TypeScript |
|---|---|---|---|
| machine: a group of states of which at most one is active; at most 32 states | `machine name { a, b }` in the `.oly`; `Machine`, `State`, `Engine::declareMachine` | `olyResolveMachine`, `olyEngineState` | `machine name { a, b }` in the `.oly`; `Machine`, `State` |
| request / read a state | `Engine::requestState`, `state`; `EngineContext::requestState`, `state`; `StateRequest<M>` | `olyEngineRequestState`, `olyEngineState` | `engine.requestState`, `engine.state`, `context.requestState`, `context.state` |
| state hook: a function that runs when a machine enters or exits a state | `Engine::onEnter`, `onExit`, `OLY_STATE_HOOK(name)` | `olyEngineAddNativeStateHook`, `olyEngineAddScriptStateHook` | `onEnter`, `onExit`, `addNativeOnEnter`, `addNativeOnExit` |
| restrict to states: a system or handler that runs only in some states | `SystemBuilder::inStates`, `Engine::setSystemStates`, `setHandlerStates`, `*StateMask` | `olyEngineSetSystemStates`, `olyEngineSetHandlerStates` | `registration.inState(...states)` |
| sub-machine: a machine bound under one state of a parent, active only while the parent is in that state | `Engine::bindSubMachine(child, parentState)` | `olyEngineBindSubMachine` | `engine.bindSubMachine` |
| scope: the machine that destroys an entity, or cancels a task, when it changes state or stops | `Commands::scopeTo`, `DirectContext::scopeTo`, `Scheduler::scopeTo` | `olyContextScopeTo`, `olyEngineScopeTaskTo` | `context.scopeTo`, `schedule.scopeTo` |
| scope tag: the tag component a machine generates; an entity that carries it is scoped to that machine | `Engine::scopeTagOf`, `machineScopeTag` | — | — |

## Schema and reflection

| Term: meaning | C++ | C API | TypeScript |
|---|---|---|---|
| schema: the `.oly` file that declares the components, tags, structs, enums, resources, events, actions and machines of a game or plugin | the generated `schema.generated.hpp` | the schema registry | the generated `<namespace>.generated.ts` |
| schema resource: a resource declared in the `.oly` | `resource Name { ... }`; a `World` resource | the reflection table | — |
| namespace: where a `.oly` declares its names: `game` for a game, `oly::<plugin>` for an engine plugin, `<plugin>` for a public plugin, `app` for the engine | the C++ namespace of the generated header | part of the qualified name | one `<namespace>.generated.ts` module |
| qualified name: the namespace and the name of a declaration (`game::Player`, `oly::essentials2d::Position`) | the generated type, spelled with its namespace | — | the `name` of an entry |
| stable id: a 64-bit id computed from the qualified name, the same in every build and process | `core::stableIdOf`, `ecs::findComponentId(stableId)` | `olyResolveComponent`, `olyResolveEvent`, `olyResolveAction`, `olyResolveMachine`, `olyResolveState` (two `uint32_t` halves) | `stableId` of an entry |
| reflection table: the constant data that describes every type of the game's schema, plugins first | `oly::app::reflectionTable()` | `olyReflection*` | — |
| type descriptor: one entry of the reflection table: qualified name, stable id, kind, size, alignment, padding, fields and enum values | `core::TypeDescriptor`, `core::FieldDescriptor`, `core::findTypeDescriptor` | `olyReflection*` | — |
| set up the game: declare the schema, then install the plugins | `oly::app::setUpGame(engine, configs)`, which calls `oly::app::declareSchema(engine)` | done by `olyEngineCreate` | done by `Runtime.createEngine` |

## Save and restore

| Term: meaning | C++ | C API | TypeScript |
|---|---|---|---|
| save: the bytes of the state the schema reflects and of the C++ resources given to `saveResource`, between two frames | `Engine::save()` | `olyEngineSave`, `olyEngineSaveData` | `engine.save()` |
| saved C++ resource: a resource outside the schema that a save holds through its own write and read functions | `Engine::saveResource<T>(name, write, read)` | — | — |
| true state: what a save holds, such as the `Parent` components; derived state is rebuilt from it in the rebuild phase | — | — | — |
| restore: load a save into a fresh `World` and `Engine`, before the first frame; a refused save changes nothing | `Engine::restore(bytes)` | `olyEngineRestore` | `engine.restore(bytes)` |
| load report: what a restore dropped, zeroed or started, or why it refused | `LoadReport` | `olyEngineLoadRefusal`, `olyEngineLoadReportCount`, `olyEngineLoadReportItem` | `LoadReport` |

## Plugins

| Term: meaning | C++ | C API | TypeScript |
|---|---|---|---|
| plugin: engine-level features a game turns on in its build | `oly::app::Plugin` (`install(engine)`); `oly_add_plugin`, `oly_add_engine_plugin`, `oly_add_game(... PLUGINS ...)` | — | — |
| install a plugin / reach an installed plugin | `Engine::installPlugin<P>()` / `Engine::plugin<P>()` | — | — |
| plugin config: the options a plugin reads once, when it installs; a change applies at the next start of the game | `P::Config`, `oly::app::PluginConfigs`, `Engine::installPlugin<P>(config)`, `Game::configurePlugins` | — | — |
| plugin settings: the options a plugin applies while the game runs, a resource on the side of the frame where the plugin applies it | `P::Settings`, `FrameRes<P::Settings>`, `Res<P::Settings>` | — | — |
| service: an implementation of a role that a plugin provides and the game chooses; read as a `World` resource | `Engine::provideService<Role>`, `Engine::chooseService<Role>`, `Engine::service<Role>`, `oly::app::Service<Role>` | — | — |
| role: the class a service implements and others use through its interface | the `Role` type argument | — | — |
| provider: a named implementation of a role | the `provider` name of `provideService` and `chooseService`; `Service<Role>::provider()` | — | — |
| frame service: a role whose chosen provider is built by a factory and lives on the frame side | `Engine::provideFrameService<Role, Provider>`, `Engine::chooseFrameService<Role>`, `Engine::frameService<Role>`, `oly::app::FrameService<Role>` | — | — |
| dimension: `2d` or `3d`, which turns on `essentials2d` or `essentials3d` | `oly_add_game(... DIMENSION 2d\|3d ...)` | — | — |
| transform: the components that place an entity and nest it | `Position`, `Rotation`, `Scale`, `Parent`, `WorldTransform`, `HasChildren` | the same names in the schema | the same names |
| propagation phase: the phase where `essentials` derives `WorldTransform` | `essentials2d::Propagation`, `essentials3d::Propagation` | — | — |
| propagate from: recompute the `WorldTransform` of given roots and their descendants at once | `essentials2d::propagateFrom` | — | — |
| body: the velocity that `physics2d` integrates into `Position` in its phase `Physics` | `oly::physics2d::Body`, `oly::physics2d::Physics` | the same names in the schema | the same names |
| collider: an entity with a `Collider` (layer and mask) and one shape that `physics2d` tests for contact | `oly::physics2d::Collider` | the same names in the schema | the same names |
| contact: a pair of colliders that touch in the current fixed step | `oly::physics2d::ContactPair`, `oly::physics2d::Contacts`, `oly::physics2d::ContactBegan`, `oly::physics2d::ContactEnded` | the events in the schema; `Contacts` is C++ only | the events; not `Contacts` |
| collider index: the read-only view of the colliders of the last `Collision`, which answers raycast, overlap and point questions | `oly::physics2d::ColliderIndex`, `oly::physics2d::RaycastHit` | `ColliderIndex` is C++ only | not visible |
| broadphase and narrowphase: the two internal steps of `physics2d.detectContacts`, the grid that finds the candidate pairs and the exact test of each; they have no public name | — | — | — |
| collision phase: the phase where `physics2d` finds the contacts | `oly::physics2d::Collision` | — | — |
| sensor: a collider that reports contacts and blocks nothing | `oly::physics2d::Sensor` | the same name in the schema | the same name |
| contact response: the step after detection that separates solid colliders and removes the velocity between them | — | — | — |
| slop: the depth the contact response leaves on purpose, so a resting contact does not flicker | `oly::physics2d::ColliderSettings::penetrationSlop` | the same name in the schema | the same name |
| camera: the 2D view resource that `camera2d` pans and zooms from its actions | `oly::camera2d::Camera`; actions `pan`, `zoomIn`, `zoomOut` | — | — |
| viewport: the logical size of the window, which the conversions between screen and world take | `oly::camera2d::Viewport` | — | — |
| camera bounds: the area of the world that the visible area stays inside | `oly::camera2d::CameraBounds` | — | the same name in the schema |
| camera target: the entity the camera follows | `oly::camera2d::CameraTarget` | — | the same name in the schema |
| trauma: how strong the shake of the camera is, from 0 to 1, falling by 1 per second | `oly::camera2d::CameraShake::trauma` | — | the same name in the schema |
| inspector: lists the archetypes and resources of a `World` and reads and writes reflected fields by path | `oly::inspector::Plugin` | — | — |
| field path: a qualified name followed by `.<field>` and `[<index>]`, which names one value of a component or resource | `inspector::Plugin::write(entity, path, text)`, `writeResource(path, text)` | — | — |
| inspector panel: the Dear ImGui window over a desktop game that shows and edits the inspector's rows | `oly::inspector_imgui::Plugin`, the phase `oly::inspector_imgui::Overlay` | — | — |
| event log: the events a game logs while it records, one CSV row each, on the clock of the images | `oly::recorder::EventLog` | — | — |

## Shapes

| Term: meaning | C++ (`oly::shapes2d`) | C API | TypeScript |
|---|---|---|---|
| shape: a circle, a box or a capsule | `Circle`, `Box`, `Capsule`; the components `CircleShape`, `BoxShape`, `CapsuleShape` | the same names in the schema | the same names |
| local shape: a shape measured in the space of its entity, before `WorldTransform` | `Circle`, `Box`, `Capsule` | the same names in the schema | the same names |
| world shape: a local shape placed in the world | `WorldCircle`, `Aabb`, `Obb`, `WorldCapsule` | the same names in the schema | the same names |
| AABB: a box whose sides are parallel to the axes, by its minimum and maximum | `Aabb` | the same name in the schema | the same name |
| OBB: a box turned by an angle, by its center, half extents, cosine and sine | `Obb` | the same name in the schema | the same name |
| capsule: the points within a radius of a segment | `Capsule`, `WorldCapsule` | the same names in the schema | the same names |
| pose: place a local shape in the world with a `WorldTransform` | `pose`, `poseAxisAligned` | — | — |
| bounds: the smallest `Aabb` that holds a world shape | `bounds` | — | — |
| ray: an origin and a unit direction | `Ray` | the same name in the schema | the same name |
| raycast: the first point where a ray meets a shape's boundary within a maximum distance | `raycast`, `RayHit` | `RayHit` in the schema | `RayHit` |
| penetration: how deep two world shapes overlap and the direction that separates them in the shortest way | `penetration`, `Penetration` | `Penetration` in the schema | `Penetration` |

## Math

| Term: meaning | C++ (`oly::math`) | C API | TypeScript |
|---|---|---|---|
| vector: two `f32`, `x` and `y`, for the operations of `math` | `Vector2`, `vectorOf` | the same name in the schema | the same name |
| 3D vector: three `f32`, `x`, `y` and `z`, for the operations of `math` | `Vector3` | the same name in the schema | the same name |
| random generator: 64 bits of state that give a repeatable sequence | `Random`; `nextBits`, `unit`, `between`, `below` | the same name in the schema | the same name |
| hash: a number from 0 to 1 that depends only on a key or an entity | `hashUnit` | — | — |

## crowd2d

| Term: meaning | C++ (`oly::crowd2d`) | C API | TypeScript |
|---|---|---|---|
| point grid: the points of the agents, rebuilt each step, that answers which of them lie within a radius | `PointGrid<T>`; `clear`, `add`, `build`, `forEachWithin` | — | — |
| separation, alignment, cohesion: the push away from a neighbour, the pull toward the mean velocity of the neighbours and the pull toward their mean position | `separation`, `Flock::alignment`, `Flock::cohesion` | — | — |
| flock: the sum over the neighbours of one agent | `Flock` | — | — |

## Assets

| Term: meaning | C++ (`oly::assets`) | C API | TypeScript |
|---|---|---|---|
| asset: data that is not code, read from a path, such as an atlas | the type a `Handle<T>` names; `asset Name` in the `.oly`, `DescriptorKind::Asset` | `OLY_DESCRIPTOR_ASSET` | — |
| asset source: the role that gives the bytes of a path and a stamp that changes with them | `AssetSource`; `MemorySource`, `FileSource` | — | — |
| handle: a slot and a generation that name an asset; `{0, 0}` is null | `UntypedHandle`, `Handle<T>`, `typed<T>`; a field `handle<Name>` in the `.oly`, `FieldType::Handle` | `OLY_FIELD_HANDLE` | `HandleSpec` (layout only) |
| lease: one count that keeps an asset alive, taken by a `load` or an `acquire` and given back by a `release`; at 0 the asset is freed at the next apply point | `AssetServer::acquire`, `release`, `applyLeases`, `LeaseChange`; `Commands::acquire`, `release` | — | — |
| loader: the function that turns the bytes of a path into an asset of one type, picked by the path's extension | `Loader<T>`, `LoadContext`, `AssetServer::registerLoader` | — | — |
| apply point: the one moment of a step where finished loads enter the stores and unleased assets are freed | `AssetServer::update`, `AssetEvent` | — | — |
| asset server: the owner of the loads, leases and loader threads | `AssetServer`, `AssetServerConfig`, `Assets<T>`; `Engine::assets`, `EngineConfig::assetLoaderThreads`, `deterministicAssets`, `assetPollMilliseconds`, `assetRoot` | — | — |
| atlas: one image and the rectangles inside it that `render2d` draws; the asset `Atlas`, loaded from an `.atlas` file | `oly::render2d::Atlas`, `AtlasRectangle`, `registerAtlasLoader` | — | — |
| canvas: the writer that turns free shapes into triangles of the triangle list; the class `Canvas` of `canvas2d` | `oly::canvas2d::Canvas` | — | — |
| font: one size of a TTF file, its metrics and its atlas; the asset `Font`, loaded from a `.ttf` path with a size | `oly::text2d::Font`, `registerFontLoaders` | — | — |
| glyph: the rectangle, the offset and the advance of one code point of a font | `oly::text2d::Glyph`, `Font::glyphOf` | — | — |
| sprite: a rectangle of an atlas drawn at an entity's `WorldTransform` by `render2d`; the component `Sprite` | `oly::render2d::Sprite` | — | — |
| triangle list: the vertices, indices and batches that `render2d` draws as free triangles; the snapshot `TriangleList` | `oly::render2d::TriangleList`, `TriangleBatch`, `Vertex` | — | — |
| tile chunk: 32 × 32 tiles of one atlas drawn as a block by `render2d`, one entity per chunk; the component `TileChunk` | `oly::render2d::TileChunk`, `ChunkSide`, `EmptyTile` | — | — |

## Environments, hosts and games

| Term: meaning | C++ | C API | TypeScript |
|---|---|---|---|
| environment: where the core runs, `web` (WASM) or `native` (desktop), with a host that drives the loop | `oly_add_game(... ENVIRONMENT web\|native ...)` | — | — |
| host: the code that owns the window or the page, drives the loop and forwards input | `oly::native_host` | — | `@oly/web-host` |
| shell: the part of a game that belongs to one environment: it derives the host's `Game`, draws and adds the systems | `desktop/main.cpp` of the template | — | `web/src/` of the template |
| fixture game: a game of `engine/testing/fixture/` that the engine's tests and benchmarks build | `oly_add_engine_test_game` | — | — |
| client: a language that calls the core through the C API; C++ is not a client | — | `oly*` | `@oly/core` |
| the game: the class a game derives, and the call that runs it | `oly::native_host::Game`, `runGame` | — | `Game`, `runGame` (`@oly/web-host`) |
| desktop window and loop | `oly::native_host::Window`, `WindowConfig`, `run`, `RunOptions` | — | `runInBrowser`, `attachBrowserInput` (`@oly/web-host`) |
| host device: a hardware resource the operating system hands to the program and the game uses to show, play or receive the player: the window, the GPU, audio, input devices; only the window and the GPU have code | `oly::app::HostWindow`, `oly::app::GpuDevice` | — | — |
| host window: the role of the window the host opens; the native host provides it as `"sdl"` | `oly::app::HostWindow`, `oly::native_host::Window`, `installWindow` | — | — |
| GPU device: the role that opens and presents the frame; a plugin provides it and the game chooses | `oly::app::GpuDevice`, `oly::sdl_renderer::Device`, `oly::render2d::Device` | — | — |
| display settings: the engine's settings for the screen, the request that the `Engine` passes to the chosen GPU device before the next frame | `oly::app::DisplaySettings`, `EngineConfig::display`, `GpuDevice::setVsync`, `GpuDevice::vsync` | — | — |
| frame receiver: who takes each finished frame from the GPU device; one at a time | `oly::app::FrameReceiver`, `oly::app::FrameImage`, `GpuDevice::setFrameReceiver` | — | — |
| event filter: a function that sees every SDL event before the action map and may withhold a key press, a mouse motion or a mouse press | `Window::addEventFilter`, `removeEventFilter`, `EventFilter` | — | — |
| script invoker: the function a client installs to run its script systems, handlers, tasks and hooks | — | `olyEngineSetScriptInvoker` | installed by `Runtime.createEngine` |
| game template: the files `oly new` copies into a new game | `templates/game/` | — | — |

## Publishing

| Term | Meaning |
|---|---|
| `oly-tools` | the archive of one platform and one version that holds `spur`, the game `Spurfile`, `toolchain.env`, `bin/oly-schema`, `template/` and `docker-compose.yaml` |
| launcher | the script `oly`, committed at the root of a game as `./oly` and optionally installed on the `PATH`: finds the game, fetches the `oly-tools` of its version and runs that version's task. A copy outside a game hands over to the game's `./oly` |
| pinned version | the `OLY_VERSION` of a game's `oly.env`: the engine release the game builds with |
| local mode | `OLY_ENGINE_DIR` names an engine checkout, and `oly` takes the tools, the template, the C++ source, `oly-schema` and the npm packages from it |
| `toolchain.env` | the file at the engine root with the toolchain versions; the Dockerfiles, `oly doctor` and the configure check read it |
| distribution | a build configured with `OLY_DISTRIBUTION`: the game the player gets. Its development plugins are out, and the host reads `oly::app::buildInfo().distribution` to resolve assets beside the executable, write a crash log and open no console |
| development plugin | a plugin a game lists in `DEV_PLUGINS`: in the game outside a distribution, absent from a package. Code that names one is inside `#if OLY_DEV_PLUGINS` |
| package | what `oly package` writes in `dist/`: the folder, the `.zip` and the symbols folder of one game, version and platform |
| symbols | the debug information of a package, split from the executable into `<package>-symbols/<build id>/`; `oly symbolize` reads it |
| build id | the identifier of one executable that the crash log and the symbols folder repeat: the GNU build id on Linux, the GUID of the `RSDS` debug entry on Windows |
| crash log | the `crash-<date and time>.log` that a distribution writes when the process dies of a fatal signal or exception |
| consumer test | the test that creates a game with `oly new` in local mode and builds and tests it |
| staged release | the release files written to `build/release/<version>/` by `./spur stage`, in GitHub's layout |

## Naming rules

- The `oly` prefix appears only in the C API (`oly*`, `OlyWorld`, `OlyEngine`, `OLY_API`). The C++ and TypeScript APIs do not repeat `oly` in names.
- An entity is born through `spawn`; no entity call is named `create`. `create` names the other objects (`olyWorldCreate`, `olyEngineCreate`, `Runtime.createEngine`).
- The variant by `ComponentId` uses the `ById` suffix. "Raw" is not a name.
- There are no aliases or compatibility `using` declarations for old names.
