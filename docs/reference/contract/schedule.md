# Schedule

[Reference](../../README.md#reference) · Why: [The game clock](../../explanation/game-clock.md)

When a scheduled task runs, what it may do, and what cancel, pause, states and an exception do to it. The calls: [Schedule in C++](../cpp/schedule.md), [Schedule in TypeScript](../typescript/schedule.md).

## `after` and `every` timing

| Call | First run | Then |
|---|---|---|
| `after(delay, ...)` | at `time + delay` | never |
| `every(interval, ...)` | at `time + interval` | every `interval` |
| `schedule(delay, interval, ...)`, `interval` 0 | at `time + delay` | never |
| `schedule(delay, interval, ...)`, `interval` above 0 | at `time + delay` | every `interval` |

- `time` is the game clock when the call is made ([The loop](loop.md#time-and-interpolation)): inside a step, the start of the step; outside `frame` and in the frame phases, the start of the next step.
- A delay is finite and not negative; an interval of `every` is finite and above 0. Anything else is a contract error.
- Due tasks run in stage 2 of a fixed step, when their due time is not after the start of the step. They run in due-time order, and tasks due at the same time run in creation order.
- The run times of an `every` are its first run time plus whole intervals: they do not drift. An `every` runs at most once per step; when several of its run times fall in one step, it runs once and its next run is the first run time after that step.
- A task runs in a later step than the one that creates it: a task created during stage 2, by another task or by itself, and one created by a system, a handler or a hook of the step run from the next step on, whatever their delay.

## The task context

- A task runs in stage 2, outside any iteration, on the thread that calls `frame`. Its structural changes are direct ([Changes and validity](changes.md#direct-and-deferred-changes)).
- It reads and writes the `World`, emits events (dispatched in stage 4 of the same step), requests states and schedules tasks, as a handler does.
- It knows its own handle and whether this is its last run: the run of a task with no interval is its last run.

## Cancel and discard

- `cancel` removes a pending task and returns `true`; for a task that is not pending it returns `false`. A task may cancel itself; a task with no interval is no longer pending while it runs.
- `isPending` is `true` from the call that creates the task until its last run starts or it is cancelled. The empty handle is never pending.
- A discard function, given with a payload, runs once with the payload when the task leaves the queue without its last run: cancelled, cleaned by the scope of a machine, or discarded when the `Engine` is destroyed. It never runs after the last run of a task with no interval: that run releases what the payload owns.
- When the `Engine` is destroyed, every pending task is discarded before any plugin is destroyed.

## Pause, states and recovery

- **Pause**: in a paused step no task runs and the clock does not move, so a task due in 2 seconds of game time still runs 2 seconds of game time after it was scheduled.
- **States**: a task is born unscoped. `scopeTo(task, machine)` ties a pending task to a machine; when the machine changes state or stops, the task is cancelled and its discard runs ([States](states.md#scope-and-clean-up)).
- **Recovery**: scheduled tasks survive a `frame` that ended with an exception, including those created in the interrupted stage 2 ([The loop](loop.md#a-system-that-throws)).
- **Save**: tasks are not saved, and a pending task makes `save` a contract error ([Save and restore](save-and-restore.md#when-save-may-be-called)).
