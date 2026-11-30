# States in TypeScript

[TypeScript client](README.md) · Concept: [States](../../explanation/concepts/states.md) · C++: [States in C++](../cpp/states.md)

When a state changes, what the scope cleans and in what order hooks run are in the [concept page](../../explanation/concepts/states.md). This page shows the TS calls. A menu, a round and a game over screen, put together: [Menu → playing → game over](../../how-to/typescript/gameplay-recipes.md#menu--playing--game-over).

## Machines and states

A `machine` of the schema is a `Machine` entry and each of its states is a `State` entry, both in the generated namespace: `machineType(qualifiedName, stableId, stateNames)` and `stateType(qualifiedName, stableId, machine, index)`. A machine has at most 32 states.

## Declare and start

A machine has **no state** (`engine.state(machine) === null`) while it is not active: for a sub-machine outside the state it is bound under. A root machine starts in its first state on the first frame. Request another one before the first frame and it moves there in step 5 of the first step:

```ts
engine.requestState(playing);   // the game machine moves to playing in step 5 of the first step
```

A machine bound under a state of another exists only while its parent is in that state, and may be bound under several states of one parent:

```ts
engine.bindSubMachine(boss, playing);   // boss exists only while the game is playing; before the first frame
```

## Change state

```ts
context.requestState(playing);   // from a system, handler, task or hook
engine.requestState(gameOver);   // from outside
```

`requestState` changes the machine that owns the state. Read the current state of a machine with `engine.state(machine)` or `context.state(machine)`. It returns the same object you declared, or `null` while the machine is not active, so compare with `===`:

```ts
if (context.state(game) === playing) {
  // ...
}
```

## Run only in some states

```ts
engine.addSystem(Phase.UpdateBefore, "startOnConfirm", startOnConfirm).inState(menu, gameOver);   // menu or gameOver of the game machine
engine.addNativeSystem(Phase.Update, "chasePlayer").inState(playing);
engine.on(PlayerDied, "endRound", endRound).inState(playing);
```

The states given for one machine are an OR and the machines named are an AND: `.inState(menu, gameOver, assault)` runs in `menu` or `gameOver` of the game machine, and only while the waves machine is in `assault`. A machine that is not active runs nothing.

## Enter and exit hooks

```ts
engine.onEnter(playing, "startRound", (context) => {
  context.spawn([Player, Position, Health], { "game::Position": { x: 480, y: 270 }, "game::Health": { value: 3 } });
  context.schedule.every(5, (task) => spawnWave(task));
});

engine.onExit(playing, "saveBest", (context) => {
  best = Math.max(best, score.score);
});
```

A hook has the type `StateHookFunction`, `(context: StateContext) => void`, and receives a `StateContext`. `fromState` is the state being left (`null` on a start) and `toState` the one being entered (`null` on a stop). When a parent leaves a state the exit hooks of its children run first, deepest first, then the parent's; on entry the parent's hooks run, then the children's.

A hook written in C++ is registered with `engine.addNativeOnEnter(playing, "name")` and `addNativeOnExit` ([C++ systems, handlers and hooks](engine-and-systems.md#c-systems-handlers-and-hooks)). The same C++ hook can serve both; `context.entering()` tells which side it is on.

## Scope: automatic clean-up

`engine.world.spawn(...)`, `context.spawn(...)` and `schedule` create unscoped: nothing is cleaned until `scopeTo` names a machine ([the concept](../../explanation/concepts/states.md#scope-automatic-clean-up)).

### Scope to a machine

```ts
engine.onEnter(playing, "startRound", (context) => {
  context.scopeTo(context.spawn([Player, Position, Health]), game);   // goes when game leaves playing

  const music = context.schedule.every(30, (task) => changeTrack());
  context.schedule.scopeTo(music, game);
});
```

`context.scopeTo(entity, machine)` is deferred in a system, like `add`, and direct in a handler, task or hook, where a dead entity throws `ContractError`. `schedule.scopeTo(task, machine)` returns `false` if the task is not pending. A machine that is not declared or not active throws `ContractError`.

For things that exist for the whole game, do not scope them.
