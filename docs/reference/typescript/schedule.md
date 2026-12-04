# Schedule in TypeScript

[TypeScript client](README.md) · Contract: [Schedule](../contract/schedule.md) · C++: [Schedule in C++](../cpp/schedule.md)

When a task runs, how pause and states affect it, and what its context can do are in the [contract](../contract/schedule.md).

## `after` and `every`

### `Engine.schedule`

```ts
get schedule(): Scheduler;
```

On `Engine` and on every context: the same `Scheduler`. Every method of the `Scheduler` throws `ContractError` after `engine.dispose()`.

### `Scheduler.after`

```ts
after(delaySeconds: number, callback: TaskFunction): TaskHandle;
```

Runs `callback` once, in the step whose start reaches the current game time plus `delaySeconds`. It throws `ContractError` for a delay that is negative or not finite (`after: delay=<value> negative or not finite`) and for a callback that is not a function (`after: the callback must be a function`).

```ts
engine.schedule.after(2, (task) => {
  task.spawn([Enemy, Position], { "essentials2d::Position": { x: 0, y: 0 } });
});
```

### `Scheduler.every`

```ts
every(intervalSeconds: number, callback: TaskFunction): TaskHandle;
```

Runs `callback` every `intervalSeconds`; the first run is one interval from now. It throws `ContractError` for an interval that is not above 0 or not finite (`every: interval=<value> must be positive and finite`) and for a callback that is not a function (`every: the callback must be a function`).

### `TaskFunction`

```ts
type TaskFunction = (task: TaskContext) => void;
```

### `TaskHandle`

```ts
interface TaskHandle {
  readonly [taskHandleBrand]: true;
}
```

An opaque value that names one task. Compare it with `===` and pass it to `cancel`, `isPending` and [`scopeTo`](states.md#schedulerscopeto). A handle of another engine throws `ContractError` in those calls (`<operation>: handle from another Engine or invalid`).

## The task context

### `TaskContext`

```ts
class TaskContext {
  get handle(): TaskHandle;
  get lastRun(): boolean;
  // and the members every context has
}
```

`handle` is the handle of this task. `lastRun` is `true` when the task does not run again: the run of an `after`. Its `spawn`, `destroy`, `add`, `remove` and `scopeTo` are direct ([The contexts](engine-and-systems.md#the-contexts)).

## Cancel and check

### `Scheduler.cancel`

```ts
cancel(handle: TaskHandle): boolean;
```

Cancels the task. Returns `true` when it was pending, and `false` when it had already run its last time or was cancelled. A task can cancel itself with `task.schedule.cancel(task.handle)`.

```ts
let remaining = 3;

engine.schedule.every(1, (task) => {
  remaining -= 1;

  if (remaining === 0) {
    task.schedule.cancel(task.handle);
  }
});
```

### `Scheduler.isPending`

```ts
isPending(handle: TaskHandle): boolean;
```

`true` while the task may still run.

## Payloads

A TypeScript task has no payload: the callback is a closure, and it captures what the task needs, with no size limit. An entity it captures may be dead when the task runs:

```ts
function stunFor(context: SystemContext, enemy: Entity, seconds: number): void {
  context.add(enemy, Stunned);

  context.schedule.after(seconds, (task) => {
    if (task.isAlive(enemy)) {
      task.remove(enemy, Stunned);
    }
  });
}
```

The engine drops the closure when the task runs its last time or is cancelled.
