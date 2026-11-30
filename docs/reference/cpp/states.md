# States in C++

[Reference](../../README.md#reference) · Concept: [States](../../explanation/concepts/states.md) · TypeScript: [States in TypeScript](../typescript/states.md)

Headers: `oly/app/state.hpp` for `Machine`, `State`, `StateMask`, `MaxStatesPerMachine` and `NoStateIndex`, `oly/app/machine.hpp` for `machineOf` and the lookups, `oly/app/state_context.hpp` for `StateContext`, and `oly/app/engine.hpp` and `oly/app/context.hpp` for the calls. When a state changes, what the scope cleans and in what order hooks run: the [concept page](../../explanation/concepts/states.md). A menu, a round and a game over screen, put together: [Menu → playing → game over](../../how-to/gameplay-recipes.md#menu--playing--game-over).

## Machines and states

A `machine name { a, b }` in a `.oly` declares a machine and its states. A machine is in one of its states, or in none while it is not active. For `machine waves { intermission, assault }` the generated code has:

```cpp
inline const oly::app::Machine waves = oly::app::machineOf<Waves>();
inline const oly::app::State intermission{waves.id, 0};
inline const oly::app::State assault{waves.id, 1};
```

```cpp
using MachineId = uint32_t;   // per process, from 1
using StateMask = uint32_t;

inline constexpr uint32_t MaxStatesPerMachine = 32;
inline constexpr uint32_t NoStateIndex = 0xFFFFFFFFu;

struct Machine { MachineId id; };
struct State { MachineId machine; uint32_t index; };   // NoStateIndex: the machine is not active
```

`MaxStatesPerMachine` is 32, one bit of a `StateMask` per state of a machine. `machineName(machine)`, `stateName(state)` and `machineStateCount(machine)` read what the schema declared, and `findMachine(stableId)` and `findState(stableId)` look a declaration up by the stable id of its qualified name. `machineOf<M>()` resolves the machine of type `M` once, so every `Engine` sees the same `MachineId`.

## Declare and start

### `Engine::declareMachine`

```cpp
void declareMachine(Machine machine);
void bindSubMachine(Machine child, State parentState);
```

`setUpGame` declares the machines of the schema, so a game does not call `declareMachine`. A machine that is not declared cannot be requested or read (`<operation>: machine "<name>" is not declared in this Engine`). `bindSubMachine` makes `child` exist only while its parent machine is in `parentState`: the child starts in its first state when the parent enters `parentState` and stops when the parent leaves it. A child may be bound under several states of one parent, and restarts when the parent moves between them. Both calls are valid only before the first `frame`. At the first `frame`, a machine bound under two parents stops with `OLY_ASSERT` (`frame: machine "<child>" is bound under two parents, "<a>" and "<b>"`), and so do machines bound in a cycle (`frame: machines bound in a cycle: <a> -> <b> -> <a>`).

A root machine, one bound under no state, starts in its first state on the first `frame`, with its `onEnter` hooks (the events they emit wait for the first step). A request made before the first `frame` applies in step 5 of the first step, as a transition from the first state. A sub-machine is not active (`NoStateIndex`) outside the state it is bound under.

**Where you own the `Engine`** (native):

```cpp
engine.requestState(game::playing);   // before the first frame: the machine starts in its first state and moves to playing in step 5 of the first step
```

**On the web**, the client requests it: [TypeScript](../typescript/states.md#declare-and-start).

## Change state

### `Engine::requestState`

```cpp
void requestState(State state);
State state(Machine machine) const;
```

`requestState` asks for a change of the machine that owns `state`. The change happens at step 5 of the fixed step, paused or not, and the last request to a machine before step 5 wins. Requests of one step apply parent first, and a request to a machine that stops in the same step is discarded. It is valid inside and outside `frame`. A machine that is not declared stops with `OLY_ASSERT` (`requestState: machine "<name>" is not declared in this Engine`). `state(machine)` has `index == NoStateIndex` while the machine is not active, and it changes only at step 5.

`context.requestState(state)` and `context.state(machine)` do the same in a handler, task or hook. A system requests with `StateRequest<M>`, a parameter for the machine of type `M` that declares a write of `ecs::resourceId<StateRequest<M>>()`, and reads `StepInfo::state(machine)`. `request(state)` with a state of another machine stops with `OLY_ASSERT`, naming both machines. Two systems of one phase that request two machines need no order; two that request one machine do. A request made in a hook takes effect in the next step.

```cpp
void startOnConfirm(oly::app::Res<const oly::input::ActionMap> actionMap, oly::app::StateRequest<game::Game> stateRequest) {
  if (actionMap->button(game::confirm).pressed) {
    stateRequest.request(game::playing);
  }
}

OLY_SYSTEM(startOnConfirm);
```

From outside the loop, call `engine.requestState(game::gameOver)`. Read the current state of a machine and compare it with the generated handle:

```cpp
if (step.state(game::game) == game::playing) {   // step: const StepInfo&
  // ...
}
```

## Run only in some states

[`Engine::setSystemStates`](engine-and-systems.md#enginesetsystemstates) restricts a system, and [`Engine::setHandlerStates`](events.md#enginesethandlerstates) restricts a handler. Each also has a form that takes a machine and a `StateMask`. The states given for one machine are an OR, and the machines named are an AND: `inStates({menu, gameOver, assault})` runs in `menu` or `gameOver` of the game machine, and only while the waves machine is in `assault`. A machine that is not active runs nothing.

### `StateMask`

```cpp
using StateMask = uint32_t;
```

One bit per state of one machine: bit `n` is the state with index `n`, and `0` removes the restriction on that machine. A mask that sets a bit of a state the machine does not have stops with `OLY_ASSERT` (`<call>: mask 0x<mask> with undeclared state (<n> states)`). The forms: [`Engine::setSystemStateMask`](engine-and-systems.md#enginesetsystemstatemask) and [`Engine::setHandlerStateMask`](events.md#enginesethandlerstatemask).

```cpp
const oly::app::StateMask menuOrGameOver = (oly::app::StateMask{1} << game::menu.index) | (oly::app::StateMask{1} << game::gameOver.index);
```

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&startOnConfirm>(oly::app::UpdateBefore{}, "startOnConfirm").inStates({game::menu, game::gameOver});
engine.addSystem<&chasePlayer>(oly::app::Update{}, "chasePlayer").inStates({game::playing});
engine.setHandlerStates(engine.on<PlayerDied>("endRound", [](oly::app::HandlerContext& context) { endRound(context, context.events<PlayerDied>()); }), {game::playing});
```

**On the web**, the client uses `.inState(...)`: [TypeScript](../typescript/states.md#run-only-in-some-states).

## Enter and exit hooks

### `Engine::onEnter`

```cpp
StateHookId onEnter(State state, std::string_view name, StateHookFunction function, void* userData = nullptr);
StateHookId onExit(State state, std::string_view name, StateHookFunction function, void* userData = nullptr);
```

Registers `function` to run when the engine enters or leaves `state`, and returns its `StateHookId`. `StateHookFunction` is `void (*)(StateContext& context)`. Hooks of one state and one moment run in registration order. The ids count `onEnter` and `onExit` hooks together. Register everything at start-up: a call during `frame` stops with `OLY_ASSERT` (`onEnter: hook "<name>" registered during frame`, or `onExit: ...`), and a state of a machine that is not declared stops with `onEnter: machine "<name>" is not declared in this Engine`. A hook runs for the state of its machine: when a parent leaves a state, the exit hooks of its children run first, deepest first, then the parent's; on entry the parent's hooks run, then the children's.

### `OLY_STATE_HOOK`

```cpp
OLY_STATE_HOOK(name)
```

Defines `void name(oly::app::StateContext& context)` and registers it by name, so every environment can find it ([C++ systems, handlers and hooks](engine-and-systems.md#c-systems-handlers-and-hooks)). The function is already the plain function that `onEnter` and `onExit` take.

```cpp
OLY_STATE_HOOK(startRound) {
  context.spawn(Player{}, Position{480.0f, 270.0f}, Health{3});
  context.schedule().every(5.0, spawnWave);
}

OLY_STATE_HOOK(saveBest) {
  Score& score = std::get<1>(context.query<Score>().single());
  score.best = std::max(score.best, score.score);
}
```

**Where you own the `Engine`** (native):

```cpp
engine.onEnter(game::playing, "startRound", startRound);
engine.onExit(game::playing, "saveBest", saveBest);
```

**On the web**, the client registers hooks by name or as closures: [TypeScript](../typescript/states.md#enter-and-exit-hooks).

### `StateContext::hookId`

```cpp
StateHookId hookId() const noexcept;
std::string_view name() const noexcept;
void* userData() const noexcept;
State fromState() const noexcept;
State toState() const noexcept;
bool entering() const noexcept;
```

A hook receives a `StateContext`, a direct context ([Direct and deferred changes](../../explanation/concepts/world-and-entities.md#direct-and-deferred-changes)), valid only during the call.

| Member | Value |
|---|---|
| `hookId()` | the id that `onEnter` or `onExit` returned for the running hook |
| `name()` | the name the hook was registered with |
| `userData()` | the pointer given at registration |
| `fromState()` | the state being left (`index == NoStateIndex` on a start) |
| `toState()` | the state being entered (`index == NoStateIndex` on a stop) |
| `entering()` | `true` in an `onEnter`; a hook registered for both moments uses it to know which side it is on |

## Scope: automatic clean-up

`world.spawn`, `context.spawn`, `Commands::spawn` and the scheduler create unscoped: nothing is cleaned until `scopeTo` names a machine ([Scope: automatic clean-up](../../explanation/concepts/states.md#scope-automatic-clean-up)).

### Scope to a machine

```cpp
void Commands::scopeTo(ecs::Entity entity, Machine machine);
void DirectContext::scopeTo(ecs::Entity entity, Machine machine);
bool Scheduler::scopeTo(TaskHandle task, Machine machine);
```

`scopeTo` ties an entity or a pending task to a machine: when the machine changes state, or stops because its parent left the state it is bound under, the entity is destroyed and the task is cancelled with its discard. The machine must be declared and active (`scopeTo: machine "<name>" is not declared in this Engine`, `scopeTo e=<index>:<generation> machine="<name>": the machine is not active`), and in a direct context the entity must be alive (`OLY_ASSERT`). In a system, `Commands::scopeTo` is deferred to the end of the phase, like `add`: the tag lands at the flush, and the entity goes at step 5 of the same step if the machine changes then. In hooks, handlers and tasks it is direct. `Scheduler::scopeTo` returns `false` if the task is not pending ([`Scheduler::cancel`](schedule.md#schedulercancel)). An entity scoped to one machine survives the change of another.

```cpp
OLY_STATE_HOOK(startRound) {
  context.scopeTo(context.spawn(Player{}, Position{480.0f, 270.0f}, Health{3}), game::game);   // goes when game leaves playing

  oly::app::TaskHandle music = context.schedule().every(30.0, changeTrack);
  context.schedule().scopeTo(music, game::game);
}
```

For things that exist for the whole game (a camera, a background), do not scope them: create them with `engine.world().spawn` before the first frame, or in a hook and leave them unscoped.
