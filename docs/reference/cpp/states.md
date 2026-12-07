# States in C++

[Reference](../../README.md#reference) · Contract: [States](../contract/states.md) · TypeScript: [States in TypeScript](../typescript/states.md)

Headers: `oly/app/state.hpp`, `oly/app/machine.hpp`, `oly/app/state_context.hpp` and `oly/app/engine.hpp`. When a change applies, the order of its hooks and what its scope cleans: [States](../contract/states.md).

## Machines and states

A `machine game { menu, playing, gameOver }` in a `.oly` declares a machine and its states. The build generates a type for the machine and one handle per machine and per state:

```cpp
struct Game {};

inline const oly::app::Machine game = oly::app::machineOf<Game>();
inline const oly::app::State menu{game.id, 0};
inline const oly::app::State playing{game.id, 1};
inline const oly::app::State gameOver{game.id, 2};
```

### `Machine` and `State`

```cpp
using MachineId = uint32_t;

struct Machine {
  MachineId id;
  constexpr bool operator==(const Machine&) const noexcept = default;
};

struct State {
  MachineId machine;
  uint32_t index;
  constexpr bool operator==(const State&) const noexcept = default;
};
```

A `MachineId` is the machine's id in the process, from 1, the same in every `Engine`; 0 is a handle read before its initialization, and a call with it stops with `OLY_ASSERT` (`<operation>: machine id 0 is unresolved (a handle read before its initialization)`). A `State` is its machine and its index in the machine's declaration, or `NoStateIndex` while the machine is not active.

### `StateMask`, `MaxStatesPerMachine` and `NoStateIndex`

```cpp
using StateMask = uint32_t;

inline constexpr uint32_t MaxStatesPerMachine = 32;
inline constexpr uint32_t NoStateIndex = 0xFFFFFFFFu;
```

A `StateMask` has one bit per state of one machine: bit `n` is the state with index `n`. `MaxStatesPerMachine` is the most states of a machine. `NoStateIndex` is the index of the state of a machine that is not active.

### `machineOf` and `MachineDefinition`

```cpp
template <class M>
struct MachineDefinition;

template <class M>
Machine machineOf();
```

The generated code specializes `MachineDefinition<M>` for the type of each machine, with `qualifiedName` and `states`, the qualified names of its states in order. `machineOf<M>()` resolves the machine once in the process: its id, its states and its scope tag, the component `M` ([Scope and clean-up](../contract/states.md#scope-and-clean-up)).

### `machineName` and the other lookups

```cpp
std::string_view machineName(Machine machine);
std::string_view stateName(State state);
uint32_t machineStateCount(Machine machine);
std::optional<Machine> findMachine(core::StableId stableId) noexcept;
std::optional<State> findState(core::StableId stableId) noexcept;
```

The qualified names and the number of states of a resolved machine. `findMachine` and `findState` look a machine or a state up by the stable id of its qualified name, `std::nullopt` when the process has not resolved it.

## Declare and start

### `Engine::declareMachine`

```cpp
void declareMachine(Machine machine);
uint32_t machineCount() const noexcept;
```

An `Engine` uses only the machines it declares ([One state per machine](../contract/states.md#one-state-per-machine)), and `setUpGame` declares those of the schema. `machineCount()` is the number it declared. Stops with `OLY_ASSERT` inside `frame` (`declareMachine: machine "<name>" declared during frame`), after the first `frame` (`declareMachine: machine "<name>" declared after the first frame`) and for a machine declared twice (`declareMachine: machine "<name>" already declared`). A call on a machine the `Engine` did not declare stops with `<operation>: machine "<name>" is not declared in this Engine`.

### `Engine::bindSubMachine`

```cpp
void bindSubMachine(Machine child, State parentState);
```

Makes `child` active only while its parent machine is in `parentState` ([Sub-machines](../contract/states.md#sub-machines)). Call it once per state for a machine bound under several states of one parent. Stops with `OLY_ASSERT` after the first `frame` (`bindSubMachine: binding after the first frame`) and for a machine or state that is not declared. The first `frame` reports a machine under two parents (`frame: machine "<child>" is bound under two parents, "<a>" and "<b>"`) and machines bound in a cycle (`frame: machines bound in a cycle: <a> -> <b> -> <a>`).

```cpp
engine.bindSubMachine(game::waves, game::playing);
```

## Change state

### `Engine::requestState`

```cpp
void requestState(State state);
State state(Machine machine) const;
```

`requestState` requests a change of the machine that owns `state`, inside or outside `frame` ([When a change applies](../contract/states.md#when-a-change-applies)). `state(machine)` is the machine's state, with `index == NoStateIndex` while it is not active. Both stop with `OLY_ASSERT` on a machine the `Engine` did not declare, and `requestState` on a state its machine does not declare (`requestState: state=<index> out of range for machine "<name>" (<n> states)`). A context has the same two calls. A system requests with [`StateRequest<M>`](engine-and-systems.md#staterequest) and reads [`StepInfo::state`](engine-and-systems.md#stepinfo).

```cpp
void endOnDeath(oly::app::Query<const game::Health, oly::ecs::With<game::Player>> players, oly::app::StateRequest<game::Game> stateRequest, const oly::app::StepInfo& step) {
  const auto [player, health] = players.single();

  if (health.value <= 0 && step.state(game::game) == game::playing) {
    stateRequest.request(game::gameOver);
  }
}

OLY_SYSTEM(endOnDeath);
```

**Where you own the `Engine`** (native):

```cpp
engine.requestState(game::playing);
```

**On the web**, the client requests it: [TypeScript](../typescript/states.md).

## Run only in some states

A system or a handler restricted to states runs only while they are active ([Systems and handlers restricted to states](../contract/states.md#systems-and-handlers-restricted-to-states)). The calls: [`SystemBuilder::inStates`](engine-and-systems.md#systembuilder), [`Engine::setSystemStates`](engine-and-systems.md#enginesetsystemstates), [`Engine::setSystemStateMask`](engine-and-systems.md#enginesetsystemstatemask), [`Engine::setHandlerStates`](events.md#enginesethandlerstates) and [`Engine::setHandlerStateMask`](events.md#enginesethandlerstatemask).

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&chasePlayer>(oly::app::Update{}, "chasePlayer").inStates({game::playing});
engine.addSystem<&spawnBoss>(oly::app::Update{}, "spawnBoss").inStates({game::playing, game::assault});
```

`spawnBoss` runs while `game` is in `playing` and `waves` is in `assault`.

**On the web**, the client restricts them by name: [TypeScript](../typescript/states.md).

## Enter and exit hooks

### `Engine::onEnter` and `Engine::onExit`

```cpp
using StateHookId = uint32_t;
using StateHookFunction = void (*)(StateContext& context);

StateHookId onEnter(State state, std::string_view name, StateHookFunction function, void* userData = nullptr);
StateHookId onExit(State state, std::string_view name, StateHookFunction function, void* userData = nullptr);
```

Registers `function` to run when its machine enters or leaves `state`, and returns its `StateHookId`; the ids count `onEnter` and `onExit` hooks together. When hooks run, and in which order: [The order of a change](../contract/states.md#the-order-of-a-change). Stops with `OLY_ASSERT` inside `frame` (`onEnter: hook "<name>" registered during frame`, and the same with `onExit`) and for a machine or a state that is not declared.

### `OLY_STATE_HOOK`

```cpp
OLY_STATE_HOOK(name)
```

Defines `void name(oly::app::StateContext& context)` and registers it by name, so a client finds it ([C++ systems, handlers and hooks](engine-and-systems.md#c-systems-handlers-and-hooks)). The body follows the macro, and `name` is a `StateHookFunction`.

```cpp
OLY_STATE_HOOK(startRound) {
  context.spawn(game::Player{}, oly::essentials2d::Position{480.0f, 270.0f}, game::Health{3});
}

OLY_STATE_HOOK(saveBest) {
  game::Score& score = std::get<1>(context.query<game::Score>().single());

  score.best = std::max(score.best, score.kills);
}
```

**Where you own the `Engine`** (native):

```cpp
engine.onEnter(game::playing, "startRound", startRound);
engine.onExit(game::playing, "saveBest", saveBest);
```

**On the web**, the client registers hooks by name: [TypeScript](../typescript/states.md).

### `StateContext`

```cpp
StateHookId hookId() const noexcept;
std::string_view name() const noexcept;
void* userData() const noexcept;
State fromState() const noexcept;
State toState() const noexcept;
bool entering() const noexcept;
```

A hook receives a `StateContext`: the calls of [`EngineContext` and `DirectContext`](engine-and-systems.md#the-contexts), and the members above. It is valid only during the call.

| Member | Value |
|---|---|
| `hookId()` | the id that `onEnter` or `onExit` returned for the running hook |
| `name()` | the name the hook was registered with |
| `userData()` | the pointer given at registration |
| `fromState()` | the state left, with `index == NoStateIndex` when the machine starts |
| `toState()` | the state entered, with `index == NoStateIndex` when the machine stops |
| `entering()` | `true` in an `onEnter`, for a function registered for both |

## Scope: automatic clean-up

What scope cleans, and when: [Scope and clean-up](../contract/states.md#scope-and-clean-up).

### Scope to a machine

```cpp
void Commands::scopeTo(ecs::Entity entity, Machine machine);
void DirectContext::scopeTo(ecs::Entity entity, Machine machine);
bool Scheduler::scopeTo(TaskHandle task, Machine machine);
```

Ties an entity or a pending task to a machine. The machine must be declared and active, and stops with `OLY_ASSERT` otherwise: in a system, `scopeTo e=<index>:<generation> machine="<name>": the machine is not active` when it runs; in a context and on the `Scheduler`, `scopeTo: machine "<name>" is not declared in this Engine` or `scopeTo: machine "<name>" is not active`. In a context the entity must be alive, as for `add` (`add e=<index>:<generation> type=<scope tag>`). `Scheduler::scopeTo` returns `false` for a task that is not pending.

```cpp
OLY_STATE_HOOK(startRound) {
  context.scopeTo(context.spawn(game::Player{}, oly::essentials2d::Position{480.0f, 270.0f}, game::Health{3}), game::game);

  const oly::app::TaskHandle music = context.schedule().every(30.0, changeTrack);

  context.schedule().scopeTo(music, game::game);
}
```

### `machineScopeTag` and `Engine::scopeTagOf`

```cpp
ecs::ComponentId machineScopeTag(Machine machine);
ecs::ComponentId scopeTagOf(const char* operation, Machine machine) const;
```

The `ComponentId` of the machine's scope tag, for `World::addById` or a query by id. `Engine::scopeTagOf` also checks that the machine is declared and active, naming `operation` in its `OLY_ASSERT`.
