# States in TypeScript

[TypeScript client](README.md) · Contract: [States](../contract/states.md) · C++: [States in C++](../cpp/states.md)

When a machine starts, when a state change applies, in what order hooks run and what a scope cleans are in the [contract](../contract/states.md). The examples use `Position` from `essentials2d` and these entries of `game.oly`:

```
tag Player
machine round { menu, playing, gameOver }
machine boss { approach, fight }
```

## Machines and states

A `machine` of the schema is a [`Machine`](schema.md#machine) and each of its states a [`State`](schema.md#state), from the generated module. The engine takes the machines of the WASM module when it is created.

## Declare and start

### `Engine.bindSubMachine`

```ts
bindSubMachine(machine: Machine, parentState: State): void;
```

Makes `machine` exist only while the machine of `parentState` is in `parentState`. A machine may be bound under several states of one parent. It throws `ContractError` after the first `frame` (`bindSubMachine machine=<name>: binding after the first frame`). A machine bound under two parents, or machines bound in a cycle, stop the WASM module at the first `frame`.

```ts
engine.bindSubMachine(boss, playing);
```

## Change state

### `requestState`

```ts
requestState(state: State): void;
```

On `Engine` and on every context. Requests that the machine of `state` move to `state` ([when the change applies](../contract/states.md)). It throws `ContractError` for a state of another runtime.

```ts
engine.requestState(playing);
```

### `state`

```ts
state(machine: Machine): State | null;
```

On `Engine` and on every context. Returns the state the machine is in, or `null` while the machine is not active. The returned object is the entry of the generated module, so it compares with `===`.

```ts
if (context.state(round) === playing) {
  drawScore(context);
}
```

## Run only in some states

[`SystemRegistration.inState`](engine-and-systems.md#systemregistrationinstate) restricts a system, and [`HandlerRegistration.inState`](events.md#handlerregistrationinstate) a handler. How several states and several machines combine is in the [contract](../contract/states.md).

```ts
engine.addSystem(Phase.UpdateBefore, "startOnConfirm", startOnConfirm).inState(menu, gameOver);
engine.addNativeSystem(Phase.Update, "chasePlayer").inState(playing);
```

## Enter and exit hooks

### `Engine.onEnter` and `Engine.onExit`

```ts
onEnter(state: State, name: string, hook: StateHookFunction): void;
onExit(state: State, name: string, hook: StateHookFunction): void;
```

Registers a TypeScript hook that runs when the machine enters, or leaves, `state`. The hooks of one state run in registration order, the C++ ones and the TypeScript ones together. It throws `ContractError` during a frame (`<onEnter|onExit> hook=<name>: registration during frame`) and after an interrupted frame.

```ts
engine.onEnter(playing, "startRound", (context) => {
  const player = context.spawn([Player, Position], { "essentials2d::Position": { x: 320, y: 180 } });

  context.scopeTo(player, round);
});
```

### `StateHookFunction`

```ts
type StateHookFunction = (context: StateContext) => void;
```

### `StateContext`

```ts
class StateContext {
  get fromState(): State | null;
  get toState(): State | null;
  // and the members every context has
}
```

`fromState` is the state being left, `null` when the machine starts. `toState` is the state being entered, `null` when the machine stops. Its `spawn`, `destroy`, `add`, `remove` and `scopeTo` are direct ([The contexts](engine-and-systems.md#the-contexts)).

### `Engine.addNativeOnEnter` and `Engine.addNativeOnExit`

```ts
addNativeOnEnter(state: State, name: string): void;
addNativeOnExit(state: State, name: string): void;
```

Registers the C++ hook declared with `OLY_STATE_HOOK(name)`. It throws `ContractError` when no C++ hook has that name (`<addNativeOnEnter|addNativeOnExit> name=<name>: no native state hook with that name (declare it with OLY_STATE_HOOK)`), and with the messages of `onEnter` for the other errors.

## Scope: automatic clean-up

An entity or a task is unscoped until `scopeTo` names a machine; then it goes when the machine changes state or stops ([Scope](../contract/states.md)).

### `SystemContext.scopeTo`

```ts
scopeTo(entity: Entity, machine: Machine): void;
```

Scopes the entity to the machine, deferred to the end of the phase. It throws `ContractError` when the machine is not active (`scopeTo machine=<name>: machine is not active`) and for a machine of another runtime.

### `scopeTo` of the other contexts

```ts
scopeTo(entity: Entity, machine: Machine): void;
```

On `HandlerContext`, `TaskContext` and `StateContext`: scopes the entity to the machine at once. It throws `ContractError` for a dead entity (`scopeTo entity=<entity>: dead entity`), when the machine is not active, and for a machine of another runtime.

### `Scheduler.scopeTo`

```ts
scopeTo(handle: TaskHandle, machine: Machine): boolean;
```

Cancels the task when the machine changes state or stops. Returns `true` when the task was pending, and `false` when it had already run its last time or was cancelled. It throws `ContractError` when the machine is not active and for a machine of another runtime.

```ts
const music = context.schedule.every(30, (task) => changeTrack(task));

context.schedule.scopeTo(music, round);
```
