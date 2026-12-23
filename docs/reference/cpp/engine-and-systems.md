# Engine, loop and systems in C++

[Reference](../../README.md#reference) · Contract: [The loop](../contract/loop.md) · TypeScript: [Engine, loop and systems in TypeScript](../typescript/engine-and-systems.md)

Headers: `oly/app/engine.hpp` (it includes `phase.hpp`, `order.hpp`, `system.hpp`, `system_descriptor.hpp`, `system_parameters.hpp`, `controls.hpp`, `save.hpp` and `timing.hpp`), `oly/app/context.hpp`, `oly/app/access.hpp`, `oly/app/game.hpp` and `oly/capi/engine.hpp`. The order of a frame, of the phases and of the systems: [The loop](../contract/loop.md). What a system declares and which systems run side by side: [Parallel systems](../contract/parallel.md).

## Create the engine

### `Engine`

```cpp
struct EngineConfig {
  double fixedHz = 60.0;
  uint32_t maxStepsPerFrame = 5;
  uint32_t maxEventRounds = 16;
  uint32_t threadCount = 1;
  uint32_t archetypeIdleCollections = 60;
  uint32_t assetLoaderThreads = 1;
  bool deterministicAssets = false;
  uint32_t assetPollMilliseconds = 250;
  std::string assetRoot = "assets";
  bool pipelined = false;
  DisplaySettings display = {};
};

explicit Engine(ecs::World& world, EngineConfig config = {});
Engine(const Engine&) = delete;
Engine& operator=(const Engine&) = delete;
~Engine();

ecs::World& world() noexcept;
uint32_t threadCount() const noexcept;
auto& assets(this auto& self) noexcept; // assets::AssetServer&, const on a const Engine
```

`archetypeIdleCollections` is the number of fixed steps an archetype stays empty before the `World` removes it, 0 never removing ([Loop](../contract/loop.md#the-fixed-step)). `fixedHz` is the number of fixed steps per second, `maxStepsPerFrame` the most steps one `frame` runs, `maxEventRounds` the most event rounds per step, and `threadCount` the threads that run a phase, the calling one included, with 0 for the machine's cores ([Threads](../contract/parallel.md#threads)). The first three must be positive: the constructor stops with `OLY_ASSERT` (`Engine: fixedHz=<value> must be positive`, `Engine: maxStepsPerFrame must be positive`, `Engine: maxEventRounds must be positive`). A `threadCount` above 1 in a web build stops with `JobPool: threadCount=<n> needs threads, which this web build lacks`. The `Engine` keeps a reference to `world`, which `world()` returns: declare the `World` first, so it outlives the `Engine`. `threadCount()` is the count in use, never 0. The destructor discards the pending tasks, then destroys the asset server (joining its loader threads), then the plugins in reverse install order.

The four `asset` fields configure the `Engine`'s [asset server](#engineassets): `assetLoaderThreads` is the number of loader threads, outside the threads of the systems, with 0 loading inside the apply point (a web build always uses 0); `deterministicAssets` makes the apply point of step N + 1 wait for every load requested up to the end of step N, for replay and tests; `assetPollMilliseconds` is the interval of hot reload, 0 turning it off; `assetRoot` is the folder the `"file"` source reads under. The C API's `olyEngineCreate` keeps the defaults.

`display` is the initial [`DisplaySettings`](#displaysettings) of the `Engine`.

```cpp
oly::ecs::World world;
oly::app::Engine engine(world, oly::app::EngineConfig{.threadCount = 0});

oly::app::setUpGame(engine);
```

[`setUpGame`](schema.md#olyappsetupgame) declares the schema and installs the plugins. A game that sets options of its plugins passes a [`PluginConfigs`](plugins.md#pluginconfigs) as its second argument. Register systems, handlers and hooks after it and before the first `frame`. On the desktop, `runGame` creates both ([Native host](../native-host.md)); on the web, the host does ([TypeScript](../typescript/engine-and-systems.md)).

### `DisplaySettings`

```cpp
struct DisplaySettings {
  bool vsync = true;
};
```

Header `oly/app/host_devices.hpp`. The `Engine` inserts it as a [frame resource](#engineinsertframeresource) when it is constructed, with the value of `EngineConfig::display`. A render system writes it through `FrameRes<DisplaySettings>`; between frames, a game writes `engine.frameResource<DisplaySettings>()`.

`DisplaySettings` is the request, whichever renderer the game chose. Before each `beginFrame` of the resolved [`GpuDevice`](../../explanation/architecture/host-devices.md#the-frame-bracket), the `Engine` calls `GpuDevice::setVsync` when `vsync` differs from the value it last passed, and always on the first frame: a change written by an extraction system reaches the device in the same frame, and one written by a render system or between frames at the start of the next frame, once, with the last value written. A frame the device skips (`beginFrame` returns false) still takes the request. With no `GpuDevice` (a headless run) nothing applies it. The mode in effect is `GpuDevice::vsync()`, which can differ from the request when the window or the driver refuses it.

### `Engine::assets`

The `Engine` owns one `assets::AssetServer` over its `World` ([Assets in C++](assets.md#server)). Register loaders through `assets()` before the first `load`. A system reaches the server as `Res<assets::AssetServer>` (`load`, `acquire`, `release`), a write, so two systems that take it in one phase need an order between them, and the slots follow the dispatch order; `Res<const assets::AssetServer>` reads the states and the events. Outside systems, call `load`, `acquire` and `release` only on the thread that calls `frame`, and not while a phase runs: they are not synchronized.

The apply point (`AssetServer::update`) runs once per fixed step, paused steps included, after the due tasks and before the first fixed-step phase ([The loop](../../explanation/the-loop.md#the-parts-of-a-step)). A load requested in step N is `Loaded` (or `Failed`) for the systems of step N + 1 in deterministic mode; otherwise at the first apply point after it finished. The leases a phase's systems stage through [`Commands`](#commands) are applied at the phase's flush, after its structural changes.

The source every load reads through is the role `assets::AssetSource` ([Services](#services)). A native build provides `"file"`, a `FileSource` rooted at `assetRoot`; a web build provides none. A test or a game provides another (`MemorySource` under `"memory"`, for instance) and, on native, chooses one. The role resolves at the first `load` or at the first `frame`, whichever is first, and a `load` with two providers and no choice stops with `OLY_ASSERT` (`service: role "oly::assets::AssetSource" has several providers (file, memory) and the game chose none`).

```cpp
oly::ecs::World world;
oly::app::Engine engine(world, oly::app::EngineConfig{.deterministicAssets = true});
engine.provideService<oly::assets::AssetSource>("memory", std::make_unique<oly::assets::MemorySource>());
engine.chooseService<oly::assets::AssetSource>("memory");
engine.assets().registerLoader<game::Text>(".txt", loadText);
```

### `Engine::insertFrameResource`

```cpp
template <class T> T& insertFrameResource(T value);
template <class T> T* tryFrameResource() noexcept;
template <class T> T& frameResource();
```

The frame side of the `Engine`: objects that live outside the `World`, found by type, which a render system reads as [`FrameRes<T>`](#frameres). A window, a renderer or a vertex buffer belong here, and a game state does not. Call them before the first `frame` or between frames, on the thread that calls `frame`. A frame resource is never saved and never hashed, and the `World` does not hold it: `world.tryResource<T>()` is `nullptr` for it. `insertFrameResource` of a type already inserted, and `frameResource<T>()` of one that is not, stop with `OLY_ASSERT` naming the type; `tryFrameResource<T>()` gives `nullptr` for it.

### `Engine::declareReflection` and `Engine::reflection`

```cpp
void declareReflection(std::span<const core::TypeDescriptor> table);
std::span<const core::TypeDescriptor> reflection() const noexcept;
```

`declareSchema` calls `declareReflection` with the game's [reflection table](schema.md#reflection-table), so a game does not. The `Engine` keeps the span, not a copy: a table declared by hand outlives the `Engine`. It is accepted once, before the first `frame` (`OLY_ASSERT`: `declareReflection: the reflection table is already declared`, `declareReflection: declared after the first frame call`). `reflection()` is empty until then.

### `oly::capi::engineOf`

```cpp
#include "oly/capi/engine.hpp"

oly::app::Engine& engineOf(OlyEngine* engine) noexcept;
```

The `Engine` behind a C API handle, for C++ code a client calls ([Export your own C functions](../../how-to/web/export-your-own-c-functions.md)).

### `BuildInfo`

```cpp
#include "oly/app/build_info.hpp"

struct BuildInfo {
  const char* game;
  const char* gameVersion;
  const char* engineVersion;
  const char* engineCommit;
  bool distribution;
};

const BuildInfo& buildInfo() noexcept;
```

What the game's build knows about itself. `oly_add_game` defines `buildInfo()` in a generated file ([CMake](../cmake.md#oly_add_game)), so a game that links `app` finds it. `game` is the CMake target, `gameVersion` is `OLY_GAME_VERSION` or empty, `engineVersion` is the engine's, `engineCommit` is 40 hex digits, with `-dirty` after them when the source had uncommitted changes, or `unknown`, and `distribution` is true in a build configured with `OLY_DISTRIBUTION`. A game may print its version from it. The strings live as long as the program.

## The loop

### `Engine::frame`

```cpp
void frame(double nowSeconds);
```

Runs one frame: the steps the elapsed time holds, then the extraction phases and the render phases ([The order of a frame](../contract/loop.md#the-order-of-a-frame)). The first call closes registration and reports every problem at once, as one `OLY_ASSERT` with one line per problem, each starting with `frame: ` ([Errors](../errors.md)); with asserts off, it throws `std::runtime_error` with that text, and so does every later call ([The first frame](../contract/loop.md#the-first-frame)). A later call fails the same way after a restriction change that lets two unordered systems conflict, until it is corrected ([Restrictions](../contract/states.md#systems-and-handlers-restricted-to-states)). A time below the previous one stops with `OLY_ASSERT` (`frame: time <now> less than the previous <previous>`). A host calls it; to call it yourself: [Drive the loop yourself](../../how-to/drive-the-loop-yourself.md).

### `Engine::registrationClosed`

```cpp
bool registrationClosed() const noexcept;
```

`true` once the first `frame` call built the schedule; it stays `false` after a registration that failed. A plugin that must act before that call, such as `profiler::Plugin::start`, asserts on it.

### The pipelined mode

`EngineConfig::pipelined` (off by default) runs the fixed steps of a frame on one simulation thread, which the `Engine` starts on the first launch and joins in its destructor, while the render phases of the same frame run on the calling thread. A frame then runs, in this order: it joins the steps of the previous frame, replays the host input, runs the extraction phases and the swap, launches the steps its time holds, and runs the render phases once the simulation thread has begun them ([The order of a frame](../contract/loop.md#the-order-of-a-frame)). The screen shows the state after the steps launched one frame earlier. Replays are equal in both modes while the extraction systems leave the simulation alone: the same input gives the same `World` ([Pipeline](../contract/loop.md#the-pipelined-mode)).

- **The `World` between two frames.** After `frame` returns, the simulation thread owns the `World`. A caller reads or writes it, a resource or a component, only after `waitForSimulation()`; `world()` makes the wait itself, and so do the other calls of [`Engine::waitForSimulation`](#enginewaitforsimulation). Without the wait it is a data race, and the `Engine` does not check it.
- **An exception in the steps.** The next `frame` rethrows it before it runs anything, once. The `frame` after that recovers as after any exception ([When a system throws](#when-a-system-throws)). `waitForSimulation` never throws: it keeps the exception for that `frame`.
- **Timings.** `systemTimings`, `flushTimings` and `blockTimings` return a copy that the `Engine` publishes: the slots of the fixed step and the rebuild when `frame` joins the steps, the others when its render phases end. After frame k + 1 returns, the fixed-step entries hold the last step that frame k launched. `Engine::frameTiming()` returns the bounds of the last frame (`FrameTiming`: the steps joined at its start, the extraction and the render), and zeros while timing is off. `SystemTiming::thread` 0 is the thread that called into the pool: the simulation thread.
- **Builds without threads.** `pipelined` on a build without threads, such as `web`, stops the `Engine` constructor with `OLY_ASSERT`.
- **Calls from inside a step** (a system, a handler, a task or a hook) never wait for themselves.
- **Waking the simulation thread.** A frame that launches steps runs its render phases only once the simulation thread has begun them, so a short render still overlaps them. The calling thread waits for the wake, up to about 1 ms per launching frame (measured in December 2026, Linux in Docker on WSL2).
- **Interpolation.** Between frames, in the render phases and in the steps that frame k launches, `interpolation()` and `StepInfo::interpolation` are the fraction left when frame k − 1 launched its steps. The steps see the value they see with the mode off, and the render sees the one of the state it draws.
- **Extraction systems that write the simulation.** A frame extracts before it launches its steps, so the first steps follow two extractions instead of one. An `Extract` system that writes a component, a resource, a command or an event the steps read makes the replay differ between the two modes.

### `Engine::waitForSimulation`

```cpp
void waitForSimulation() const noexcept;
```

Returns when no fixed step is running. It returns at once on the simulation thread and on a worker of the pool that runs its systems, when none was launched and with the pipelined mode off, and it never throws: an exception that the steps threw waits for the next `frame`. These calls wait first: `world`, `assets`, `service`, `save`, `setHidden`, `actions`, `declareAction`, `schedule`, `pause`, `resume`, `paused`, `time`, `requestState`, `state`, `emit`, `declareEvent`, `on`, `onEnter`, `onExit`, `setWhilePaused`, `setSystemStates`, `setSystemStateMask`, `setHandlerStates`, `setHandlerStateMask` and `setTimingEnabled`. `hostInput` and `insertFrameResource` never wait: they touch only the frame side.

### `Engine::setHidden`

```cpp
void setHidden(bool hidden);
```

While hidden, `frame` runs nothing. Hiding releases every held button; showing makes the next `frame` only record the time ([Hidden](../contract/loop.md#hidden)).

### `Engine::inFrame`

```cpp
bool inFrame() const noexcept;
```

`true` while `frame` runs, and while the simulation thread runs steps.

## Register systems

A system is a function whose parameters declare what it reads and writes ([System parameters](#system-parameters)):

```cpp
void spin(oly::app::Query<oly::essentials2d::Rotation> rotations, const oly::app::StepInfo& step) {
  const float angle = 3.14159f * step.fixedDeltaTime;

  rotations.each([angle](oly::essentials2d::Rotation& rotation) {
    rotation.angle += angle;
  });
}

OLY_SYSTEM(spin);
```

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&spin>(oly::app::Update{}, "spin").inStates({game::playing});
```

**On the web**, the client registers it by name: [TypeScript](../typescript/engine-and-systems.md).

### `Engine::addSystem`

```cpp
template <auto Function, class P>
SystemBuilder addSystem(P phase, std::string_view name);
SystemBuilder addSystem(ScheduleKey phase, std::string_view name, const SystemDescriptor& descriptor);
```

Registers `Function` in the phase `P`, with the access its parameters declare. A captureless lambda passes as `+[](...) {}`. Names are unique in one `Engine` and break ties in the order ([Phases and their order](../contract/loop.md#phases-and-their-order)). Stops with `OLY_ASSERT` on a repeated name (`addSystem: system "<name>" already registered`), inside `frame` (`addSystem: system "<name>" registered during frame`) and after the first `frame` (`addSystem: "<name>" registered after the first frame`). The second form takes a phase key and a descriptor ([`systemDescriptor`](#systemdescriptor)).

### `SystemBuilder`

```cpp
template <class S> SystemBuilder& inSet();
template <class S> SystemBuilder& before();
template <auto Function> SystemBuilder& before();
SystemBuilder& before(std::string_view systemName);
template <class S> SystemBuilder& after();
template <auto Function> SystemBuilder& after();
SystemBuilder& after(std::string_view systemName);
SystemBuilder& whilePaused(bool whilePaused = true);
SystemBuilder& inStates(std::initializer_list<State> states);
SystemId id() const noexcept;
```

What `addSystem` returns. `inSet<S>()` puts the system in the set `S`. Each `before` or `after` adds one constraint against a set (`<S>`), every registration of a function (`<&f>`) or one system (`"name"`). `whilePaused` is [`setWhilePaused`](#enginesetwhilepaused), `inStates` is [`setSystemStates`](#enginesetsystemstates), and `id()` is the `SystemId`. A type used both as a set and as a phase stops with `OLY_ASSERT` (`inSet: type "<name>" is used as both a phase and a set`, and the same with `addSystem`).

### `Engine::setWhilePaused`

```cpp
void setWhilePaused(SystemId system, bool whilePaused);
```

A `whilePaused` system of a fixed-step phase runs only in paused steps, and every other one only in unpaused steps ([Which systems run](../contract/loop.md#which-systems-run)). A system of a `Frame` or `Rebuild` phase stops with `OLY_ASSERT` (`setWhilePaused: frame system "<name>" cannot be whilePaused`, `setWhilePaused: rebuild system "<name>" cannot be whilePaused`); when the phase is declared after the call, the first `frame` reports it.

### `Engine::setSystemStates`

```cpp
void setSystemStates(SystemId system, std::initializer_list<State> states);
```

Restricts the system to the given states, in every phase ([Systems and handlers restricted to states](../contract/states.md#systems-and-handlers-restricted-to-states)). An empty list removes every restriction. Stops with `OLY_ASSERT` inside `frame` (`setSystemStates: state restriction during frame`), for a `SystemId` that `addSystem` did not return (`setSystemStates: system=<id> out of range (<n> systems)`), for a machine the `Engine` did not declare (`setSystemStates: machine "<name>" is not declared in this Engine`) and for a state its machine does not declare (`setSystemStates: state=<index> out of range for machine "<name>" (<n> states)`). After the first `frame`, a change that lets two unordered systems [kept apart by their states](../contract/parallel.md#conflicts) run in one state does not stop this call: the next `frame` [fails](../errors.md) until the restriction is corrected.

### `Engine::setSystemStateMask`

```cpp
void setSystemStateMask(SystemId system, Machine machine, StateMask mask);
```

Sets the restriction for one machine as a mask: bit `n` is the state with index `n`. It replaces the restriction for that machine and keeps the others; a mask of 0 removes it. A bit of a state the machine does not declare stops with `OLY_ASSERT` (`setSystemStates: mask 0x<mask> with a state that machine "<name>" does not declare (<n> states)`), with the other messages of `setSystemStates`. It is checked by the next `frame` as `setSystemStates` is.

```cpp
const oly::app::StateMask menuOrGameOver = (oly::app::StateMask{1} << game::menu.index) | (oly::app::StateMask{1} << game::gameOver.index);

engine.setSystemStateMask(spinId, game::game, menuOrGameOver);
```

## Snapshots

### `Engine::addSnapshot`

```cpp
template <class T> void addSnapshot();
```

Two default-constructed instances of `T` that the `Engine` owns: the front, which the render phases read as `Extracted<T>`, and the back, which an `Extract` system fills as `ExtractInto<T>`. They swap after the extraction phases of each frame, so the back instance is two extractions old when a system fills it: a system that fills it every frame clears what it does not overwrite (`std::vector::clear` keeps the capacity). `T` is default constructible. Before the first frame, once per type (`OLY_ASSERT` naming `addSnapshot` and the type).

An extraction phase runs on the calling thread, with a change tick and a flush like any phase. A system of it with `Changed<T>` sees the changes since the last fill of the same instance, not since its last run: its change ticks are per instance. An extraction system is never `whilePaused` (`extraction system "<name>" cannot be whilePaused`), and it runs in every frame that is not hidden, a paused one included.

```cpp
struct Positions { std::vector<Position> list; };

void extractPositions(oly::app::Query<const Position> rows, oly::app::ExtractInto<Positions> positions) {
  positions->list.clear();
  rows.each([&](oly::ecs::Entity, const Position& position) { positions->list.push_back(position); });
}

void draw(oly::app::Extracted<Positions> positions, oly::app::FrameRes<Renderer> renderer);

engine.addSnapshot<Positions>();
engine.addSystem<&extractPositions>(oly::app::Extract{}, "extractPositions");
engine.addSystem<&draw>(oly::app::Render{}, "draw");
```

### A render phase

A system of a render phase (a phase of the `Frame` schedule) takes `Extracted<T>`, `FrameRes<T>`, `StepInfo` and `SystemInfo`, and nothing that reaches the `World`: `Query`, `Lookup`, `Res`, `Commands`, `Events`, `Tasks`, `StateRequest`, `ecs::World&` and `ExtractInto<T>` stop the first `frame` ([Errors](../errors.md)). A render phase runs on copies that the `Engine` takes after the swap of the snapshots: the `StepInfo` (`time`, `fixedDeltaTime`, `interpolation`, `paused`) and the current states of the machines. So `inStates` of a render system tests the states at the synchronization point, and `StepInfo::state` returns them. A render phase records no command and no event and flushes nothing, so its `FlushTiming` is 0 ns. `StepInfo::launchedSteps` is the number of fixed steps launched for the frame; it is 0 until the pipelined mode ([Parallel](../contract/parallel.md)) and in a frame that launched none.

## Phases and constraints

The built-in phases and the schedules are tags in `oly/app/phase.hpp`:

```cpp
struct FixedStep {};
struct Frame {};
struct Rebuild {};
struct Extraction {};
struct UpdateBefore {};
struct Update {};
struct UpdateAfter {};
struct Render {};
struct RebuildDerived {};
struct ExtractBefore {};
struct Extract {};

using PhaseId = uint32_t;
enum class ScheduleKind : uint8_t { FixedStep, Frame, Rebuild, Extraction };
using ScheduleKey = uint32_t;
```

When each runs and how they are ordered: [Phases and their order](../contract/loop.md#phases-and-their-order). A phase or a set is any type you declare as one; one type is never both.

```cpp
struct Physics {};
struct Spatial {};

engine.addPhase<Physics>(oly::app::FixedStep{}).after<oly::app::Update>().before<oly::app::UpdateAfter>();
engine.set<Spatial>().before<&collide>();
engine.addSystem<&collide>(oly::app::UpdateAfter{}, "collide").inSet<Spatial>().after("moveAll");
```

### `Engine::addPhase` and `Engine::phase`

```cpp
template <class P, class Schedule>
PhaseBuilder addPhase(Schedule schedule);
template <class P>
PhaseBuilder phase();
```

`addPhase` declares the phase `P` in the schedule `FixedStep{}`, `Frame{}` or `Rebuild{}`; another type does not compile (`addPhase: the schedule is FixedStep, Frame or Rebuild`). Declaring it twice stops with `OLY_ASSERT` (`addPhase: phase "<name>" already declared`). `phase<P>()` adds constraints to a phase declared now or later, by a plugin for example. Both stop after the first `frame` (`addPhase: "<name>" registered after the first frame`, `phase: ...`).

### `PhaseBuilder`

```cpp
template <class Q> PhaseBuilder& before();
template <class Q> PhaseBuilder& after();
```

Each call adds one constraint between this phase and the phase `Q`.

### `Engine::set` and `SetBuilder`

```cpp
template <class S>
SetBuilder set();

template <class S> SetBuilder& before();
template <auto Function> SetBuilder& before();
SetBuilder& before(std::string_view systemName);
template <class S> SetBuilder& after();
template <auto Function> SetBuilder& after();
SetBuilder& after(std::string_view systemName);
```

`set<S>()` returns the builder of the set `S`. Each `before` or `after` orders every member of `S` against a set, every registration of a function, or one system by name.

### `Engine::orderSystems`

```cpp
void orderSystems(SystemId first, SystemId second);
```

Adds one constraint: `first` runs before `second`. An id out of range stops with `OLY_ASSERT` (`orderSystems: system=<first> or <second> out of range (<n> systems)`).

### `Engine::phaseId` and `Engine::phaseName`

```cpp
template <class P>
PhaseId phaseId() const;
std::string_view phaseName(PhaseId phase) const;
```

`phaseId<P>()` is the id of a declared phase (`OLY_ASSERT`: `phaseId: phase "<name>" not declared`); ids follow declaration order, the built-in phases first. `phaseName` is the name of the phase type.

### `systemDescriptor`

```cpp
struct SystemDescriptor {
  void (*declare)(Access& access);
  void (*resolve)(detail::ResolveContext& context, detail::SystemSlots& slots);
  void (*run)(const detail::SystemSlots& slots, detail::RunContext& context);
  SystemFunctionKey key;
};

template <auto Function>
const SystemDescriptor& systemDescriptor();
```

The descriptor of a system function, one instance per function. `OLY_SYSTEM` registers it by name, and the second form of `addSystem` takes it. `declare` fills the declared access.

## C++ systems, handlers and hooks

Three macros register a function **by name** when the program starts, so a client finds it from a string (the C API's `olyEngineAddNative*`, [C API](../c-api.md)). A game with no client registers plain functions and needs none of them.

| Macro | Defines | Native registration |
|---|---|---|
| `OLY_SYSTEM(name);` | nothing: it goes after the definition of the function `name` | `engine.addSystem<&name>(phase, "name")` |
| `OLY_HANDLER(name, EventType)` | `void name(HandlerContext& context, std::span<const EventType> events)` | `engine.on<EventType>("name", ...)` ([Events in C++](events.md#oly_handler)) |
| `OLY_STATE_HOOK(name)` | `void name(oly::app::StateContext& context)` | `engine.onEnter(state, "name", name)`, `onExit` ([States in C++](states.md#oly_state_hook)) |

`OLY_SYSTEM` needs `oly/app/system.hpp` and `oly/app/system_descriptor.hpp`; `OLY_HANDLER` is in `oly/app/handler.hpp` and `OLY_STATE_HOOK` in `oly/app/state.hpp`.

## System parameters

A system takes up to 16 parameters, each of one of the types below (`addSystem: a system takes at most 16 parameters`). Any other type does not compile (`addSystem: this parameter type is not a system parameter (...)`), and neither does a write through a `const` one. What each declares: [Declared access](../contract/parallel.md#declared-access).

| Parameter | Gives |
|---|---|
| `Query<Ts...>` | `each`, `eachBlock`, `single`, `trySingle`, `eachParallel`, `eachBlockParallel` ([Queries in C++](queries.md)) |
| `Lookup<const T>`, `Lookup<T>` | `get(entity)`, `tryGet(entity)`, `has(entity)`, `changed(entity)` |
| `Res<const T>`, `Res<T>` | `get()`, `operator*`, `operator->` |
| `ExtractInto<T>` | `get()`, `operator*`, `operator->`; the back instance of a snapshot, mutable |
| `Extracted<T>` | `get()`, `operator*`, `operator->`; the front instance of a snapshot, `const` |
| `FrameRes<const T>`, `FrameRes<T>` | `get()`, `operator*`, `operator->`; a frame resource, outside the `World` |
| `Commands` | deferred `spawn`, `destroy`, `add`, `remove`, `addById`, `removeById`, `scopeTo`, `acquire`, `release`; `isAlive` |
| `Events<E>` | `emit(event)` |
| `Tasks` | `schedule`, `after`, `every` |
| `StateRequest<M>` | `request(state)` |
| `const StepInfo&` | the clock, the pause and the states at the start of the phase |
| `const SystemInfo&` | the running system's id, name, phase and schedule |
| `ecs::World&` | the `World`, with direct changes; the system is exclusive |

A `Res<T>` whose resource is not inserted, and an `Events<E>` whose event is not declared, stop the first `frame` with the system's name.

### `Query`

```cpp
template <class... Ts>
class Query;
```

`Ts` are `T`, `const T`, `ecs::With<...>`, `ecs::Without<...>` and `ecs::Changed<T>`, in any order. It forwards to the `ecs::Query` the `World` caches for the components and filters ([Queries in C++](queries.md)), with the ticks of its system ([The ticks of a system](../contract/changes.md#the-ticks-of-a-system)), and adds the parallel loops. With a `Changed`, `eachBlock`, `eachBlockParallel`, `single` and `trySingle` do not compile. Inside a parallel loop of the system whose `Query` writes a component, `each`, `eachBlock`, `single` and `trySingle` of a `Query` that reads it stop with `OLY_ASSERT` ([The callback of a parallel query](../contract/parallel.md#the-callback-of-a-parallel-query)).

### `Lookup`

```cpp
template <class T>
class Lookup {
 public:
  T& get(ecs::Entity entity) const;
  T* tryGet(ecs::Entity entity) const noexcept;
  bool changed(ecs::Entity entity) const;
  bool has(ecs::Entity entity) const noexcept;
};
```

One component of any entity, as `World::get`, `tryGet` and `has` ([World and entities in C++](world-and-entities.md#read-and-write-values)). `Lookup<T>::get` and `tryGet` mark with the tick of the system, and `Lookup<const T>` never marks. `changed` tells whether the component changed since the system last ran; a dead entity or one without `T` stops with `OLY_ASSERT` (`changeTickOf e=<index>:<generation> type=<T>`). Inside a parallel loop of the system whose `Query` writes `T`, `get`, `tryGet` and `changed` stop with `OLY_ASSERT` ([The callback of a parallel query](../contract/parallel.md#the-callback-of-a-parallel-query)). A tag takes only `Lookup<const Tag>`, with `has` alone: `Lookup<Tag>` does not compile (`Lookup<Tag> is not allowed; use Lookup<const Tag>, which gives has only`).

### `Res`

```cpp
template <class T>
class Res {
 public:
  T& get() const noexcept;
  T& operator*() const noexcept;
  T* operator->() const noexcept;
};
```

A resource of the `World` ([Resources](world-and-entities.md#resources)), or one of the `Engine`'s own controls, which a system reaches the same way: `Res<PauseRequest>`, `Res<const input::ActionMap>`, `Res<Scheduler>` and `Res<assets::AssetServer>` ([`Engine::assets`](#engineassets)). A control is the one of the `Engine` that runs the system.

### `FrameRes`

```cpp
template <class T>
class FrameRes {
 public:
  T& get() const noexcept;
  T& operator*() const noexcept;
  T* operator->() const noexcept;
};
```

A frame resource, `T` or `const T`: an object of the `Engine`'s frame side, outside the `World`, inserted with [`Engine::insertFrameResource`](#engineinsertframeresource). Only an extraction phase or a render phase takes it. A system of a fixed-step or rebuild phase that takes one stops the first `frame` (`system "<name>" of phase "<P>" of the fixed step takes "<parameter>", which only extraction and render phases may take`). A render phase takes frame resources, `Extracted<T>`, `StepInfo` and `SystemInfo`, and nothing that reaches the `World` ([A render phase](#a-render-phase)). A `FrameRes<T>` whose frame resource is not inserted stops the first `frame` with the system's name. Two systems of one phase that take the same frame resource, one of them as a write, need an order between them, as for `Res<T>`.

### `ExtractInto` and `Extracted`

```cpp
template <class T> class ExtractInto { public: T& get() const noexcept; T& operator*() const noexcept; T* operator->() const noexcept; };
template <class T> class Extracted { public: const T& get() const noexcept; const T& operator*() const noexcept; const T* operator->() const noexcept; };
```

The two instances of a snapshot added with [`Engine::addSnapshot`](#snapshots). `ExtractInto<T>` is the back instance, which a system of an extraction phase fills; `Extracted<T>` is the front instance, which the extraction phases and the render phases read. A system that takes `ExtractInto<T>` in any other phase stops the first `frame` (in a render phase: `... takes "<parameter>", which only an extraction phase may write`). Two extraction systems that take the same `ExtractInto<T>` need an order between them. A snapshot that was not added stops the first `frame` (`system "<name>" needs snapshot "<Type>", which is not added`).

### `Commands`

```cpp
ecs::Entity spawn();
template <class... Ts>
ecs::Entity spawn(Ts&&... components);
void destroy(ecs::Entity entity);
template <class T>
void add(ecs::Entity entity, T&& value);
template <class T>
void remove(ecs::Entity entity);
void addById(ecs::Entity entity, ecs::ComponentId componentId, void* value);
void removeById(ecs::Entity entity, ecs::ComponentId componentId);
void scopeTo(ecs::Entity entity, Machine machine);
void acquire(assets::UntypedHandle handle);
void release(assets::UntypedHandle handle);
template <class T>
void acquire(assets::Handle<T> handle);
template <class T>
void release(assets::Handle<T> handle);
bool isAlive(ecs::Entity entity) const noexcept;
```

`acquire` and `release` stage one owner lease more or less on an asset ([Leases](assets.md#leasechange-and-assetserverapplyleases)). They do not enter the command buffer: the phase appends the systems' leases in dispatch order and hands them to the asset server at its flush, after the structural changes, every `+1` before every `-1`, so an `acquire` and a `release` of one handle in a phase keep the asset. An asset whose count reaches 0 is freed at the next apply point. A stale handle stops the flush with `OLY_ASSERT` (`applyLeases handle=<slot>:<generation> ...: stale handle`).

Records structural changes for the flush that ends the phase ([Direct and deferred changes](../contract/changes.md#direct-and-deferred-changes)). `spawn` returns the handle at once. `scopeTo` adds the machine's scope tag at the flush; the machine must be active when the system runs (`OLY_ASSERT`: `scopeTo e=<index>:<generation> machine="<name>": the machine is not active`). `isAlive` reads the `World`, so it stays `true` after a `destroy` until the flush. A system with `Commands` runs alone ([Systems that run alone](../contract/parallel.md#systems-that-run-alone)).

```cpp
void removeDead(oly::app::Query<const game::Health, oly::ecs::With<game::Enemy>> enemies, oly::app::Commands commands) {
  enemies.each([&](oly::ecs::Entity entity, const game::Health& health) {
    if (health.value <= 0) {
      commands.destroy(entity);
    }
  });
}

OLY_SYSTEM(removeDead);
```

### `Events`

```cpp
template <class E>
class Events {
 public:
  void emit(const E& event);
};
```

Emits an event of a declared type; the system's events are dispatched in stage 4 of the step ([When events are dispatched](../contract/events.md#when-events-are-dispatched)). `E` must be trivially copyable (`Events<E>: the event must be trivially copyable`).

### `Tasks`

```cpp
template <class... Arguments> TaskHandle schedule(Arguments&&... arguments);
template <class... Arguments> TaskHandle after(Arguments&&... arguments);
template <class... Arguments> TaskHandle every(Arguments&&... arguments);
```

The three calls of [`Scheduler`](schedule.md#after-and-every), with the same arguments. `cancel`, `isPending` and `scopeTo` are on `Res<Scheduler>`. A system with `Tasks` runs alone.

### `StateRequest`

```cpp
template <class M>
class StateRequest {
 public:
  void request(State state);
};
```

Requests a state of the machine of type `M`, as `Engine::requestState` ([When a change applies](../contract/states.md#when-a-change-applies)). A state of another machine stops with `OLY_ASSERT` (`request: state "<state>" is of machine "<other>", not of the machine "<machine>" of this StateRequest`).

```cpp
void startOnConfirm(oly::app::Res<const oly::input::ActionMap> actions, oly::app::StateRequest<game::Game> stateRequest) {
  if (actions->button(game::confirm).pressed) {
    stateRequest.request(game::playing);
  }
}

OLY_SYSTEM(startOnConfirm);
```

### `LateActions`

```cpp
class LateActions {
 public:
  const input::ActionMap& operator*() const noexcept;
  const input::ActionMap* operator->() const noexcept;
};
```

The action state that the steps launched in this frame read: the host input queued by `hostInput()` is already in it. Only a system of an extraction or a render phase takes it; a fixed-step system that does stops the first `frame`, like `FrameRes<T>`. The simulation never reads it.

### `StepInfo`

```cpp
struct StepInfo {
  double time;
  float fixedDeltaTime;
  float interpolation;
  bool paused;
  const detail::MachineStates* machines;

  State state(Machine machine) const noexcept;
};
```

The values at the start of the phase, the same for every system of one phase run ([Time and interpolation](../contract/loop.md#time-and-interpolation)). `paused` is the pause request read when the phase starts. `state(machine)` has `index == NoStateIndex` while the machine is not active.

### `SystemInfo`

```cpp
struct SystemInfo {
  SystemId id;
  std::string_view name;
  PhaseId phase;
  ScheduleKind schedule;
};
```

The running system's `SystemId`, the name it was registered with, its phase and its schedule, for a function registered several times. It is valid only during the call.

### `Access` and `conflictsBetween`

```cpp
struct Access {
  std::vector<ecs::ComponentId> componentReads, componentWrites;
  std::vector<ecs::ResourceId> resourceReads, resourceWrites;
  bool exclusive = false;
  bool allocates = false;

  void readComponent(ecs::ComponentId id);
  void writeComponent(ecs::ComponentId id);
  void readResource(ecs::ResourceId id);
  void writeResource(ecs::ResourceId id);
};

enum class ConflictKind : uint8_t { Component, Resource, Exclusive };

struct Conflict {
  ConflictKind kind;
  uint32_t id;
  bool firstWrites;
  bool secondWrites;
};

std::vector<Conflict> conflictsBetween(const Access& first, const Access& second);
```

The declared access of a system, as `SystemDescriptor::declare` fills it: sorted lists with no repetition. `writeComponent` and `writeResource` replace a read of the type with a write, and `readComponent` and `readResource` add nothing to a type already written. `allocates` is set by `Commands` and `Tasks`. `conflictsBetween` returns every type both touch where one writes, components first, in id order, or a single `Exclusive` entry when either is exclusive ([Conflicts](../contract/parallel.md#conflicts)).

## The contexts

A handler, a scheduled task and a state hook receive a context instead of parameters. Each is valid only during the call, and its structural changes are direct ([Direct and deferred changes](../contract/changes.md#direct-and-deferred-changes)).

| Context | Base | Own members |
|---|---|---|
| `HandlerContext` | `DirectContext` | `eventType()`, `handlerId()`, `name()`, `userData()`, `events<T>()`, `eventCount()`, `eventData()` ([Events in C++](events.md#the-handler-context)) |
| `TaskContext` | `DirectContext` | `handle()`, `lastRun()`, `payload<P>()` ([Schedule in C++](schedule.md#the-task-context)) |
| `StateContext` | `DirectContext` | `hookId()`, `name()`, `userData()`, `fromState()`, `toState()`, `entering()` ([States in C++](states.md#statecontext)) |

### `EngineContext`

```cpp
float fixedDeltaTime() const noexcept;
double time() const noexcept;
void requestState(State state);
State state(Machine machine) const;
void pause() noexcept;
void resume() noexcept;
bool paused() const noexcept;
input::ActionMap& actions() const noexcept;
template <class... Ts, class... Filters>
ecs::Query<Ts...>& query(Filters... filters);
template <class T>
T& get(ecs::Entity entity);
template <class T>
T* tryGet(ecs::Entity entity) noexcept;
template <class T>
bool has(ecs::Entity entity) const noexcept;
bool isAlive(ecs::Entity entity) const noexcept;
template <class T>
T& resource();
template <class T>
T* tryResource() noexcept;
template <class T>
void emit(const T& event);
Scheduler& schedule() const noexcept;
```

The calls every context has. They forward to the `Engine` and the `World`: `query`, `get`, `tryGet`, `has`, `isAlive`, `resource` and `tryResource` as on [the `World`](world-and-entities.md) (`resource` with nothing inserted is a contract error; no context inserts a resource), `requestState` and `state` as on [the `Engine`](states.md#enginerequeststate), and `emit` as [`Engine::emit`](#engineemit), dispatched as [When events are dispatched](../contract/events.md#when-events-are-dispatched) says.

### `DirectContext`

```cpp
ecs::Entity spawn();
template <class... Ts>
ecs::Entity spawn(Ts&&... components);
void destroy(ecs::Entity entity);
template <class T>
void add(ecs::Entity entity, T&& value);
template <class T>
void remove(ecs::Entity entity);
void addById(ecs::Entity entity, ecs::ComponentId componentId, void* value);
void removeById(ecs::Entity entity, ecs::ComponentId componentId);
void scopeTo(ecs::Entity entity, Machine machine);
```

The direct structural changes, as the `World` calls of the same names ([World and entities in C++](world-and-entities.md)). `scopeTo` adds the machine's scope tag at once ([Scope to a machine](states.md#scope-to-a-machine)).

## Emit from the host

### `Engine::emit`

```cpp
template <class T>
void emit(const T& event);
```

Emits an event from the code that owns the `Engine`, inside or outside `frame` ([When events are dispatched](../contract/events.md#when-events-are-dispatched)). `T` must be declared (`OLY_ASSERT`: `emit: event "<T>" not declared`).

```cpp
engine.emit(game::EnemyDied{oly::ecs::NullEntity, 0.0f, 0.0f});
```

## Services

Headers: `oly/app/service.hpp` for `Service`, `oly/app/engine.hpp` for the calls.

A role is a class others use through its interface. A provider is a named implementation of a role. A plugin provides one in `install`, and the game chooses among the providers of a role. See [Plugins](../../explanation/plugins.md#a-plugin-provides-a-role).

### `Engine::provideService`, `Engine::chooseService` and `Engine::service`

```cpp
template <class Role>
void provideService(std::string_view provider, std::unique_ptr<Role> implementation);
template <class Role>
void chooseService(std::string_view provider);
template <class Role>
Role* service();

template <class Role>
class Service {
 public:
  Service(Role& implementation, std::string_view provider) noexcept;
  Service(const Service&) = delete;
  Service& operator=(const Service&) = delete;
  Service(Service&&) noexcept = default;
  Service& operator=(Service&&) noexcept = default;
  Role& get() noexcept;
  const Role& get() const noexcept;
  std::string_view provider() const noexcept;
};
```

`provideService` registers the `implementation` under the name `provider`; the `Engine` owns it and destroys it after the plugins. `chooseService` names the provider the role uses, whatever the order the plugins installed in, and may be called before or after the providers are provided.

A role resolves once, at the first `service<Role>()` call or at the first `frame`, which resolves every role. It resolves to the chosen provider, or to the only one when none was chosen, and inserts a `Service<Role>` resource in the `World`: a system reads it as `Res<const Service<Role>>`. A second `Engine` over the same `World` leaves the resource the first one inserted; its own provider stays reachable through its `service<Role>()`. A role with no provider resolves to `nullptr` and inserts no resource, so a system that takes `Res<Service<Role>>` for it stops the first `frame` (`system "<name>" needs resource`).

`get` gives the implementation and `provider` the name it was provided under. Take a `Service` by reference: it cannot be copied, because a copy of a `const Service` would reach every method of the role. `Res<const Service<Role>>` declares a read and reaches only the `const` methods of the role. `Res<Service<Role>>` reaches all of them and declares a write, so it [conflicts](../contract/parallel.md#conflicts) with every other system that takes the service. A `const` method of a role may be called by several systems at the same time: the author of the role keeps it safe for that, because the engine cannot check it.

Call `service<Role>()` only outside systems, on the thread that calls `frame`, and not while a phase runs: it is not synchronized, and neither is the pointer it returns. A system reaches the role through `Res<Service<Role>>` or `Res<const Service<Role>>`.

`OLY_ASSERT`: `provideService: role "<Role>" already provided by "<provider>"`; `provideService` and `chooseService` after the role resolved (`... after the role was resolved`); at resolution, several providers and no choice (`service: role "<Role>" has several providers (<names>) and the game chose none`) and a choice no one provided (`service: role "<Role>" has no provider "<name>" to use as the choice`).

## Time and interpolation

### `Engine::time`

```cpp
double time() const noexcept;
double fixedDeltaTime() const noexcept;
double interpolation() const noexcept;
uint32_t maxStepsPerFrame() const noexcept;
```

`time()` is the game clock and `fixedDeltaTime()` the length of a step, both in seconds; `interpolation()` is how far the accumulator is into the next step ([Time and interpolation](../contract/loop.md#time-and-interpolation)). A context has `time()` and `fixedDeltaTime()` (a `float`); a system reads `StepInfo`. `maxStepsPerFrame()` is `EngineConfig::maxStepsPerFrame`, the steps a frame may run.

## Pause

### `Engine::pause`

```cpp
void pause() noexcept;
void resume() noexcept;
bool paused() const noexcept;
```

Set and read the pause request ([Pause](../contract/loop.md#pause)). A context has the same three calls.

### `PauseRequest`

```cpp
class PauseRequest {
 public:
  void pause() noexcept;
  void resume() noexcept;
  bool requested() const noexcept;
};
```

The `Engine`'s pause request, which a system reaches as `Res<PauseRequest>`.

```cpp
void pauseOnPress(oly::app::Res<const oly::input::ActionMap> actions, oly::app::Res<oly::app::PauseRequest> pauseRequest) {
  if (actions->button(game::pause).pressed) {
    pauseRequest->pause();
  }
}

void resumeOnPress(oly::app::Res<const oly::input::ActionMap> actions, oly::app::Res<oly::app::PauseRequest> pauseRequest) {
  if (actions->button(game::pause).pressed) {
    pauseRequest->resume();
  }
}
```

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&pauseOnPress>(oly::app::UpdateBefore{}, "pauseOnPress").before<&resumeOnPress>();
engine.addSystem<&resumeOnPress>(oly::app::UpdateBefore{}, "resumeOnPress").whilePaused();
```

The two write `PauseRequest` in one phase, so they need a constraint ([Conflicts](../contract/parallel.md#conflicts)); the `whilePaused` one runs only in paused steps, the other only in unpaused ones.

## When a system throws

An exception from a system, a handler, a task, a state hook or an observer leaves `frame` and reaches its caller, and `inFrame()` stays `true`. The next `frame` call recovers before it runs anything ([A system that throws](../contract/loop.md#a-system-that-throws)).

## Save and restore

What a save holds and when each call is allowed: [Save and restore](../contract/save-and-restore.md). The steps: [Save and restore](../../how-to/save-and-restore.md).

### `Engine::save`

```cpp
std::vector<std::byte> save() const;
```

Returns the save of the `World` and the `Engine`. Stops with `OLY_ASSERT` (`save: called inside a frame`, `save: no reflection table declared; setUpGame declares it, or call declareReflection`, `save: events pending: <types>`, `save: <n> scheduled tasks pending; tasks are not saved`, `save: machine "<name>" has a state request pending`, `save: type=<name> has no stable id: only schema types are saved`, `save: type=<name> is not in the reflection table`, `save: the resource "<name>" is not in the World`, `save: the resource "<name>" wrote <n> bytes, more than the 4294967295 a save holds for one`, `image: e=<index>:<generation> is reserved, flush the command buffer first`).

### `Engine::restore`

```cpp
LoadReport restore(std::span<const std::byte> bytes);
```

Loads a save into a fresh `World` and `Engine` and returns what it did. Stops with `OLY_ASSERT` (`restore: called after the first frame call`, `restore: the Engine was already restored`, `restore: no reflection table declared; setUpGame declares it, or call declareReflection`, `restore: the World already held an entity`, `restore: the resource "<name>" is not in the World`). A save this build cannot read is a refusal in the report, never an `OLY_ASSERT`, and changes nothing.

```cpp
oly::ecs::World world;
oly::app::Engine engine(world);

oly::app::setUpGame(engine);

const oly::app::LoadReport report = engine.restore(bytes);
```

### `Engine::saveResource`

```cpp
template <class T>
void saveResource(std::string_view qualifiedName, void (*write)(const T& resource, std::vector<std::byte>& bytes), std::expected<T, std::string> (*read)(std::span<const std::byte> bytes));
```

Saves a C++ resource that the schema cannot describe, such as a list of variable length. `save` calls `write`, which appends the bytes of the resource to an empty vector. `restore` calls `read` with those bytes, and the value it returns replaces the resource; an error refuses the save, before anything is written, with the text `the C++ resource <name> of the save cannot be read: <error>`. The bytes come from a file, so `read` checks them before it uses them. A `T` that a `.oly` declares does not compile: `save` already holds it.

Call it before the first `frame` and before `restore`, once per type and once per name; `qualifiedName` is `<plugin>::<Type>` and names no schema type. It stops with `OLY_ASSERT` (`saveResource: "<name>" registered after the first frame call`, `saveResource: "<name>" registered after restore`, `saveResource: "<name>": type <Type> is already saved as "<name>"`, `saveResource: "<name>": the name is already registered`, `saveResource: "<name>" names a schema type`). The resource must be in the `World` at `save` and at `restore`. An example: [Write a plugin](../../how-to/write-a-plugin.md#7-save-what-the-schema-cannot-describe).

### `LoadReport`

```cpp
struct LoadReport {
  std::string refusal;
  std::vector<std::string> droppedTypes;
  std::vector<std::string> droppedFields;
  std::vector<std::string> zeroedFields;
  std::vector<std::string> droppedMachines;
  std::vector<std::string> startedMachines;
  std::vector<std::string> failedAssets;

  bool loaded() const noexcept;
};
```

`loaded()` is `refusal.empty()`. `refusal` says why the save was refused; the lists say what a loaded save dropped, zeroed or started ([A save from another build](../contract/save-and-restore.md#a-save-from-another-build)), and `failedAssets` the saved assets that did not load again, as `<path>: <error>` ([What restore does](../contract/save-and-restore.md#what-restore-does)). A refused report holds only the refusal.

## Time per system

### `Engine::setTimingEnabled`

```cpp
void setTimingEnabled(bool enabled);
bool timingEnabled() const noexcept;
```

Timing is off by default. While it is on, each phase run records the time of every system that runs and of the flush that ends the phase. Handlers, tasks and hooks are not timed. The clock is `std::chrono::steady_clock`, coarse on MinGW under Wine and on WASM, so a system that ran may measure 0 ns. Off, a frame pays one branch per phase. A call inside `frame` stops with `OLY_ASSERT` (`setTimingEnabled: called during frame`).

```cpp
engine.setTimingEnabled(true);
engine.frame(nowSeconds);

for (const oly::app::SystemTiming& timing : engine.systemTimings()) {
  if (timing.ran) {
    std::printf("%.*s: %llu ns\n", static_cast<int>(timing.name.size()), timing.name.data(), static_cast<unsigned long long>(timing.nanoseconds));
  }
}
```

### The records of a frame

```cpp
const FrameRecord& lastFrameRecord() const noexcept;
bool pipelined() const noexcept;
```

With timing on, the `Engine` keeps the records of every fixed step of a frame, not only the last one. `lastFrameRecord()` returns the record of the last frame that returned with timing on. It is empty before that frame and while timing is off. `pipelined()` is `EngineConfig::pipelined`.

A `FrameRecord` (`oly/app/frame_record.hpp`) holds:

- `frame()`: the frame's `FrameTiming`, which `Engine::frameTiming()` returns too.
- `steps()`: one `StepTiming` (`startNanoseconds`, `endNanoseconds`) per fixed step, in order, at most `maxSteps()`.
- `stepSystems(step)` and `stepFlushes(step)`: the `SystemTiming` and `FlushTiming` entries of the fixed-step phases, as they were when that step ended. `stepSystemCount()` and `stepFlushCount()` are their sizes.
- `stepBlocks(step, slot)`: the `BlockTiming` entries of `stepSystems(step)[slot]` in that step.
- `frameSystems()` and `frameFlushes()`: the entries of the extraction phases, then of the render phases. A system of a render phase that did not run in this frame has `ran == false`.

In [the pipelined mode](#the-pipelined-mode) the steps of a record are the ones its frame joined, which the frame before launched, so a step can start before the render of the record before it ends.

The finished record does not change while the next frame runs, so a system of frame k + 1 reads frame k. A reference to it is valid until the next `frame` returns, and the names in it until the next `setTimingEnabled`. The storage is allocated when the timing slots are built: a timed frame allocates nothing for it.

### `Engine::systemTimings` and `Engine::flushTimings`

```cpp
std::span<const SystemTiming> systemTimings() const noexcept;
std::span<const FlushTiming> flushTimings() const noexcept;
```

- Timing off, or before the first `frame`: both spans are empty.
- After the first `frame`, `systemTimings()` has one entry per system in dispatch order (the rebuild phases, then the fixed-step phases, then the frame phases) and `flushTimings()` one entry per phase in the same order, each with `ran == false` and 0 ns until its phase runs.
- Each phase run overwrites the entries of its phase: after a frame, the fixed-step entries hold the last step and the frame entries the last frame. A frame with no step keeps the entries of the last step.
- The spans, and the names in them, stay valid until the next `setTimingEnabled` call, which resets every entry.

### `Engine::blockTimings`

```cpp
std::span<const BlockTiming> blockTimings(SystemId system) const;
```

The records of the system's last run, one per thread that took blocks of its parallel queries, summed over its parallel queries in that run. Empty while timing is off, for a system with no parallel query and for one that did not run. Same validity as `systemTimings`.

### `SystemTiming`, `BlockTiming` and `FlushTiming`

```cpp
struct SystemTiming {
  SystemId system;
  std::string_view name;
  PhaseId phase;
  std::string_view phaseName;
  bool ran;
  uint64_t nanoseconds;
  uint32_t thread;
  uint64_t startNanoseconds;
  uint64_t endNanoseconds;
  uint32_t blocks;
};

struct BlockTiming {
  uint32_t thread;
  uint64_t startNanoseconds;
  uint64_t endNanoseconds;
  uint32_t blocks;
};

struct FlushTiming {
  PhaseId phase;
  std::string_view phaseName;
  uint64_t nanoseconds;
  uint64_t startNanoseconds;
  uint64_t endNanoseconds;
};
```

`ran` is `false` when the pause or the system's states skipped it. `startNanoseconds` and `endNanoseconds` count from the `setTimingEnabled(true)` call, and `nanoseconds` is their difference. `thread` is the thread that ran the system, 0 for the one that calls `frame`. `blocks` is the number of blocks of its parallel queries in that run, 0 for a system with none. A `BlockTiming` spans from the thread's first block's start to its last block's end. A `FlushTiming` spans the flush that ends its phase, on the same clock: it starts after the phase's systems, `nanoseconds` is `endNanoseconds - startNanoseconds`, and a render phase, which flushes nothing, records both at the end of the phase. The types are in `oly/app/timing.hpp`.

## Host devices

A host device is a role that the host or a plugin fills. Two roles exist: `HostWindow` (the window and its logical size) and `GpuDevice` (`beginFrame`, `present`, `setFrameReceiver`, `setVsync`). Both are in `oly/app/host_devices.hpp`. They hold nothing from SDL, so `app` serves `web` too.

### `FrameReceiver`

```cpp
struct FrameImage {
  std::span<const uint8_t> pixels;
  Extent size;
  uint32_t rowBytes;
};

class FrameReceiver {
 public:
  virtual ~FrameReceiver() = default;
  virtual void receive(const FrameImage& image) = 0;
};
```

`GpuDevice::setFrameReceiver(FrameReceiver* receiver)` gives the finished frames to one receiver; `nullptr` turns it off. A class that derives from `GpuDevice` implements it.

- While a receiver is set, each `present` of a begun frame calls `receive` once, before `present` returns, on the thread that called `frame`. A frame that `beginFrame` skipped calls nothing.
- The image is the whole window in window pixels, with the letterbox bars and the `Overlay` phase. It does not depend on the viewport, clip, scale or render target that a draw system left behind.
- Rows go from top to bottom. Each pixel is four bytes: red, green, blue and alpha. The alpha has no meaning. `rowBytes` may be larger than `size.width * 4`.
- `pixels` is valid only inside `receive`.
- What `receive` throws leaves `present`, then `Engine::frame`. The device stays usable: the next `beginFrame` works.
- Setting a receiver while another is set stops with `OLY_ASSERT` ([Errors](../errors.md#plugins)). The device does not own the receiver.

### `letterbox`

`letterbox(Extent pixels, Extent logical)` returns the `Viewport` (in window pixels) where the logical area lands. The area keeps its aspect ratio and is centered. The rule matches SDL3's `SDL_LOGICAL_PRESENTATION_LETTERBOX`:

- A side of zero in either extent gives `{0, 0, 0, 0}`.
- If the logical aspect is greater than the window's, the width is the window's and the height is `floor(logical.height * scale)`.
- Otherwise the height is the window's and the width is `floor(logical.width * scale)`.
- The offset on the free axis is half of what is left, and it is not rounded.

## Frame services

Header: `oly/app/frame_service.hpp` for `FrameService` and `FrameServiceFactory`, `oly/app/engine.hpp` for the calls.

A frame service is a role whose chosen provider lives on the frame side: the `World` never sees it. A role is a class others use through its interface (`GpuDevice`, `HostWindow`); a provider is a named implementation of it.

### `Engine::provideFrameService`, `Engine::chooseFrameService` and `Engine::frameService`

```cpp
template <class Role, class Provider>
void provideFrameService(std::string_view provider, FrameServiceFactory<Provider> factory);
template <class Role>
void chooseFrameService(std::string_view provider);
template <class Role>
Role* frameService();

template <class Role>
struct FrameService {
  Role* implementation;
  std::string_view provider;
};

template <class Provider>
using FrameServiceFactory = std::function<std::unique_ptr<Provider>(Engine& engine)>;
```

`FrameService` exposes a `Role*` with no `const` view, unlike [`Service`](#services), because one thread runs the frame side.

The choice rules are those of [Services](#services): a provider name once per role, a choice before the role resolves, one provider resolves with no choice, and several with no choice stop with `OLY_ASSERT` naming the role and the providers. The choice never depends on the install order. `Provider` must derive from `Role`.

- **Only the chosen factory runs.** The others are dropped unrun, so an unchosen provider never opens a device.
- A role resolves at the first `frameService<Role>()` call or at the first `frame`, which resolves every role, before the systems' parameters resolve.
- A factory may call `engine.frameService<OtherRole>()`, which resolves that role on demand. A cycle between factories stops with `OLY_ASSERT` naming both roles.
- A factory may return null (no window to draw on, a headless run): the role then resolves to no provider, `frameService<Role>()` returns `nullptr` and no frame resource is inserted.
- The resolved provider is inserted twice as a frame resource: as `FrameService<Role>`, for code that needs only the role, and under its own type `Provider`, for the systems of the plugin that provided it. A render system draws through `FrameRes<Provider>`, never by casting the role. A system that takes `FrameRes<Provider>` of an unchosen provider gets the error `needs frame resource "<Type>", which is not inserted`.
- Teardown: the `Engine` destroys the plugins first, then the frame services in reverse resolution order (a `GpuDevice` before the `HostWindow` its factory read), then the frame resources.

All three calls are for the thread that calls `frame`. A plugin or the host calls `provideFrameService` and `chooseFrameService` before the role resolves.
