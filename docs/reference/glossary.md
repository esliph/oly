# Glossary

The same verb stands for the same concept in C++, in the C API and in TS.

| Concept | C++ (`oly::ecs`, `oly::app`, `oly::input`) | C API | TS (`@oly/core`) |
|---|---|---|---|
| create entity | `World::spawn()`, `spawn(components...)`, `CommandBuffer::spawn()` | `olyEntitySpawn`, `olyDirectSpawn` (TS handler, task and hook) | `World.spawn` |
| destroy / alive | `destroy`, `isAlive` | `olyEntityDestroy`, `olyEntityIsAlive` | `destroy`, `isAlive` |
| add / remove / has | `add`, `remove`, `has` | `olyComponentAdd/Remove/Has` | `add`, `remove`, `has` |
| read (exists by contract) / if it exists | `get` -> `T&` / `tryGet` -> `T*` | `olyComponentGet` | `get` -> copy |
| query / iterate | `query<Ts...>`, `each`, `eachBlock` | `olyQueryCreate`, `olyQueryBegin/End` | `query`, `eachBlock` |
| read the only row of a query (exactly one / at most one) | `Query::single()` -> `tuple<Entity, Ts&...>` / `trySingle()` -> `optional` | (`olyQueryBegin/End`) | `query.single()` / `trySingle()` -> `SingleRow` (copy) |
| game (fixed) step / hidden tab | `Engine::frame(nowSeconds)`, `setHidden` | `olyEngineFrame`, `olyEngineSetHidden` | `Engine.frame`, `setHidden` |
| pause / resume | `Engine::pause`, `resume`, `paused`; `PauseRequest::pause/resume` (`Res<PauseRequest>`) | `olyEnginePause/Resume/IsPaused` | `pause`, `resume`, `paused` |
| register system | `Engine::addSystem<&f>(phase, name)`, `OLY_SYSTEM(name);` (by name) | `olyEngineAddNativeSystem` (by name), `olyEngineAddScriptSystem` | `addSystem`, `addNativeSystem` |
| system order: a constraint between two systems, phases or sets (then name order) | `SystemBuilder::before/after`, `Engine::orderSystems`, `PhaseBuilder`, `SetBuilder` | `olyEngineOrderSystems` | `SystemRegistration.before` / `after` |
| phase: a group of systems that runs together and ends with one flush (the built-ins are `UpdateBefore`, `Update`, `UpdateAfter`, `Render`, `RebuildDerived`) | `Engine::addPhase<P>(FixedStep{}, Frame{} or Rebuild{})`, `Engine::phase<P>()`, `PhaseId`, `Engine::phaseId<P>()` | — | — |
| schedule: when a phase runs (`FixedStep`: each fixed step; `Frame`: once per frame, after the steps; `Rebuild`: once, on the first frame) | `FixedStep`, `Frame`, `Rebuild` | — | — |
| rebuild phase: the schedule that builds derived state (an index, a cache) from the true state, once, on the first frame, before the root machines start; a new game and a restored one run the same systems | `Rebuild`, `RebuildDerived` | `olyEngineAddNativeSystem(engine, 4, name)` | `Phase.RebuildDerived` |
| change tick: the 64-bit counter that a row carries per data component, set when the row enters a table or a mutable access writes it, and that `Changed<T>` compares with the tick of the system's last run | `World::changeTick`, `changeTickOf<T>`, `Tick` | — | — |
| snapshot: the bytes of a save, a self-describing little-endian format of the types, the allocator, the clock, the machines, the `.oly` resources and the archetypes | `Engine::save()` | `olyEngineSave`, `olyEngineSaveData` | `engine.save()` |
| restore: loads a snapshot into a fresh `World` and `Engine` before the first frame; exact when every type matches, by field name otherwise, and a refusal changes nothing | `Engine::restore(bytes)` | `olyEngineRestore` | `engine.restore(bytes)` |
| load report: what a restore dropped, zeroed or started, or why it refused | `LoadReport` | `olyEngineLoadRefusal`, `olyEngineLoadReportCount`, `olyEngineLoadReportItem` | `LoadReport` |
| `WorldImage`: the `World`'s storage as views (allocator, archetypes in creation order, entities and column blocks), the boundary between `ecs` and the save format | `World::image()`, `World::restore(image)` | — | — |
| system set: a tag that groups systems so a constraint names them together | `Engine::set<S>()`, `SystemBuilder::inSet<S>()` | — | — |
| constraint: one `before`/`after` that orders two phases, sets, functions or systems; the rest runs in name order | `PhaseBuilder`, `SetBuilder`, `SystemBuilder::before/after`, `Engine::orderSystems` | — | — |
| `StepInfo`, `SystemInfo`: the clock, state and pause at the start of the phase, and the system's name and id | `StepInfo`, `SystemInfo` (system parameters) | — | — |
| engine controls: the request to change state or to pause, and the actions, as the system's own `Engine` sees them | `StateRequest<M>`, `Res<PauseRequest>`, `Res<const ActionMap>` | — | — |
| system runs while paused | `Engine::setWhilePaused` | `olyEngineSetWhilePaused` | `SystemRegistration.whilePaused()` |
| deferred structural change (inside a system) | `Commands::spawn/destroy/add/remove` | `olySystemSpawn/Destroy/Add/Remove` | `context.spawn/destroy/add/remove` |
| observer: run code when an entity gains (**on add**) or loses (**on remove**) a component | `World::onAdd<T>`, `onRemove<T>`, `observeById(kind, componentId, ...)`, `removeObserver`; `ObserverContext` | — | — |
| implied component: added with the component that implies it, removed with its last implier | `World::imply<T, Implied>()` | — | — |
| resource: one object per type owned by the `World` | `World::insertResource<T>`, `resource<T>`, `tryResource<T>` | — | — |
| declare component / tag (order = ComponentId) | the generated `struct Name { ... }` / `struct Name {}` | (schema types, when the `OlyEngine` is created) | `component Name { ... }` / `tag Name` in the `.oly` schema |
| declare struct / enum / resource (the layout follows natural alignment; a resource is a `World` resource) | the generated `struct Name { ... }` / `enum class Name : uint8_t { ... }`, one per declaration | the reflection table (`olyReflection*`) | `struct Name { ... }` / `enum Name { a, b }` / `resource Name { ... }` in the `.oly` schema |
| declare event (order = dispatch order) | `Engine::declareEvent<T>(name)` | (schema events, when the `OlyEngine` is created) | `event Name { ... }` in the `.oly` schema |
| emit event | `Engine::emit`, `Events<T>::emit`, `HandlerContext::emit` | `olyEngineEmit` | `context.emit` |
| declare action | `ActionMap::declareButton/declareAxis2d/declarePointer` | (schema actions, when the `OlyEngine` is created) | `action name: kind` in the `.oly` schema |
| bind action to physical button | `ActionMap::bind`, `clearBindings`, `isBound` | `olyEngineBindButton/BindAxis2d`, `olyEngineClearBindings`, `olyEngineIsBound` | `engine.actions.bind/clearBindings/isBound` |
| deliver host input | `buttonDown`, `buttonUp`, `pointerMove`, `releaseAll` | `olyEngineButtonDown/Up`, `olyEnginePointerMove`, `olyEngineReleaseAll` | `engine.actions.buttonDown/buttonUp/pointerMove/releaseAll` |
| read action in the step | `ActionMap::button/axis2d/pointer` (`context.actions()`) | `olyEngineActionSnapshot` (read without crossing) | `context.actions.button/axis2d/pointer` |
| register handler (batch per round) | `Engine::on<T>(name, function)` | `olyEngineAddScriptHandler` | `Engine.on` |
| handler by name | `OLY_HANDLER(name, EventType)` | `olyEngineAddNativeHandler` | `addNativeHandler` |
| schedule task (game clock) | `Scheduler::after/every` (`engine.schedule()`, `context.schedule()`) | `olyEngineScheduleScriptTask` | `schedule.after/every` |
| cancel / query task | `Scheduler::cancel/isPending` | `olyEngineCancelTask`, `olyEngineIsTaskPending` | `schedule.cancel/isPending` |
| declare a machine and its states (order = index in the machine) | `Engine::declareMachine(machine)` | (schema machines, when the `OlyEngine` is created) | `machine name { a, b }` in the `.oly` schema |
| request / read state | `Engine::requestState`, `state`; `EngineContext::requestState/state` | `olyEngineRequestState`, `olyEngineState` | `engine.requestState`, `engine.state`, `context.requestState/state` |
| state hook | `Engine::onEnter/onExit(state, name, function)`, `OLY_STATE_HOOK(name)` (by name) | `olyEngineAddNativeStateHook` (by name), `olyEngineAddScriptStateHook` | `onEnter`, `onExit`, `addNativeOnEnter/addNativeOnExit` |
| call script code | — (C++ code is called directly) | `olyEngineSetScriptInvoker` (per engine, dispatch by `kind`) | installed by `Runtime.createEngine` |
| restrict to states | `Engine::setSystemStates/setHandlerStates` (and `*StateMask`) | `olyEngineSetSystemStates/SetHandlerStates` | `registration.inState(...states)` |
| scope to a machine | `Commands/DirectContext::scopeTo`, `Scheduler::scopeTo` | `olyContextScopeTo`, `olyEngineScopeTaskTo` | `context.scopeTo`, `schedule.scopeTo` |
| machine: a group of states of which one is active at a time | `Machine`, `State`, `Engine::declareMachine` | `olyEngineState(engine, machine)` | `machine name { a, b }` in the `.oly`, a `Machine` in the generated module |
| sub-machine: a machine bound under one state of a parent, active only while the parent is in that state | `Engine::bindSubMachine(child, parentState)` | `olyEngineBindSubMachine` | `engine.bindSubMachine(child, state)` |
| scope: the machine that cleans up an entity or a task when it changes state or stops | `scopeTo(entity, machine)` | `olyContextScopeTo`, `olyEngineScopeTaskTo` | `context.scopeTo`, `schedule.scopeTo` |
| namespace: where a `.oly` declares its names (`game` for a game, `oly::<plugin>` for an engine plugin, `<plugin>` for a public one) | the C++ namespace of the generated header | the same, in the qualified name | one `<namespace>.generated.ts` module |
| qualified name: the namespace and the name of a declaration (`game::Turret`, `oly::essentials2d::Position`) | the generated type or handle, spelled with its namespace | — | `name` of an entry (`"game::Turret"`) |
| reflection table: the constant data that describes every type of the game's schema | `oly::app::reflectionTable()` (generated, in `schema_reflection.generated.cpp`) | — | — |
| type descriptor: one entry of the reflection table: qualified name, stable id, kind, size, alignment, padding, fields and enum values | `core::TypeDescriptor`, `core::FieldDescriptor`, `core::findTypeDescriptor` | — | — |
| stable id: a 64-bit id computed from the qualified name, the same in every build and process | `core::stableIdOf`, `ecs::TypeInfo::stableId`, `ecs::findComponentId(stableId)` | `olyResolveComponent`, `olyResolveEvent`, `olyResolveAction`, `olyResolveState` (two `uint32_t` halves) | `stableId` of an entry |
| the game: the class a game derives, and the call that runs it | `oly::native_host::Game`, `runGame` (`oly/native_host/game.hpp`) | none | `Game`, `runGame` (`@oly/web-host`) |
| set up the game: declare the schema (events, actions, states), then install the plugins | `oly::app::setUpGame(engine)` (generated, in `game_setup.generated.cpp`); it calls `oly::app::declareSchema(engine)` (generated, in `schema_declaration.generated.cpp`); on native, `runGame` calls it | (done by `olyEngineCreate`) | (done by `Runtime.createEngine`) |
| plugin: engine-level functionality a game turns on in its build | `oly::app::Plugin` (`install(engine)`); `oly_add_plugin(NAME <p> ...)` in CMake, turned on with `oly_add_game(... PLUGINS ...)` | — | — |
| place an entity and nest it | `Position`, `Rotation`, `Scale`, `Parent`, `WorldTransform` (`essentials2d` or `essentials3d`, turned on by `oly_add_game(... DIMENSION 2d\|3d ...)`) | the same names, in the generated schema | the same names |
| install a plugin / reach an installed plugin | `Engine::installPlugin<P>()` / `Engine::plugin<P>()` | — | — |
| surface: the World resource that holds the desktop window, its renderer and the event filters | `oly::native_host::Surface` | — | — |
| event filter: a callback that sees every SDL event before the action map and may withhold a key press, a mouse motion or a mouse press | `Surface::addEventFilter`, `removeEventFilter`, `EventFilter` | — | — |
| field path: a qualified name followed by `.<field>` and `[<index>]`, which names one value of a reflected component, tag or resource | `oly::inspector::Plugin::write(entity, path, text)`, `writeResource(path, text)` | — | — |
| inspector panel: the Dear ImGui window that lists a World and edits its fields on the desktop host | `oly::inspector_imgui::Plugin`, the phase `oly::inspector_imgui::Overlay` | — | — |
| desktop window and loop | `oly::native_host::Window` (`WindowConfig`), `oly::native_host::run(engine, window, options)` | — | — |
| environment: a place where the core runs, with a host that drives the loop and forwards input | `oly_add_game(... ENVIRONMENT web\|native ...)` | — | `runInBrowser`, `attachBrowserInput` (`@oly/web-host`) |
| client: a language that calls the core through the C API (C++ is not a client) | — | `oly*` | `@oly/core` |
| game template: the files `oly new` copies into a new game | `templates/game/` | — | — |
| variant by ID | `ById` suffix: `addById`, `removeById`, `hasById`, `getById`, `tryGetById`, `queryById` | (all by ID) | — |

## Publishing

These terms have no C API or TS form. Details: [Publishing](../explanation/architecture/publishing.md).

| Term | Meaning |
|---|---|
| `oly-tools` | the archive of one platform and one version that holds `spur`, the game `Spurfile`, `toolchain.env`, `bin/oly-schema`, `template/` and `docker-compose.yaml` |
| launcher | the `oly` script (POSIX sh) committed at the root of a game as `./oly`: finds the game, fetches the `oly-tools` of its version and runs that version's `Spurfile` |
| pinned version | the `OLY_VERSION` of a game's `oly.env`: the engine release the game builds with |
| local mode | `OLY_ENGINE_DIR` names an engine checkout, and the launcher takes the tools, the C++ source, `oly-schema` and the npm packages from it instead of from a release |
| `toolchain.env` | the file at the engine root with the toolchain versions; the Dockerfiles, `oly doctor` and the configure check read it |
| consumer test | the test that creates a game with `oly new` and builds and tests it, as a user of `oly` would |
| staged release | the release files written to a local folder (`./spur stage`) with GitHub's layout, which `OLY_RELEASE_URL` points the launcher at before anything is published |

## Naming rules

- The `oly` prefix appears only in the C API (`oly*`, `OlyWorld`, `OLY_API`) and in what is internal to `capi` (`OlyModule`). The C++ and TS APIs do not repeat `oly` in names. The reason is in [Modules and boundaries](../explanation/architecture/modules-and-boundaries.md#vocabulary-rules).
- `create` does not exist as a name for an entity: an entity is born through `spawn`. `create` stays for the other objects (`olyWorldCreate`, `olyEngineCreate`, `Runtime.createEngine`).
- "Raw" does not exist as a name: the variant by `ComponentId` uses the `ById` suffix.
- There are no aliases or compatibility `using` declarations for old names.
