# Game clock

[Docs](../README.md#explanation)

The engine keeps one clock for gameplay: the number of completed, unpaused fixed steps times `fixedDeltaTime`. The scheduler runs code on that clock, once after a delay (`after`) or on a period (`every`). This page explains why delays count game time and not wall time, why scheduled tasks live in the engine and not in the `World`, and when a timer stored in a component is the better tool.

What a game relies on (when a task runs, the task context, cancelling, pause and states) is in [Schedule](../reference/contract/schedule.md).

## Why the game clock

A wave timer of five seconds should mean five seconds of play. If the player pauses for a minute, or the tab is hidden, or a slow frame drops steps, the timer should not fire early. The game clock gives that for free: it advances only when a step completes unpaused, so a paused or hidden game has a frozen clock, and steps the loop discarded to catch up never advanced it ([The loop](the-loop.md#why-a-fixed-step)).

The clock is also exact. It is a step count, not a sum of floating-point deltas, so an `every(0.5)` task fires at exactly 0.5, 1.0, 1.5 seconds of game time, and its tenth run is at exactly ten intervals. A period shorter than a step fires once per step, never several times in one.

Due tasks run early in the step, after input capture and before the phases. A task can spawn the wave its systems then move in the same step.

## Why tasks are not entities

The scheduler is a priority queue in the engine, ordered by due time and then by creation order. Tasks could have been entities with a timer component, which would have given the `World`'s machinery to them for free. That was rejected: the tasks would show up in the game's own queries, and the engine would keep its internal state in the game's `World`. The accepted cost is that scope for tasks is implemented apart from scope for entities, with the same rule ([States and scope](states-and-scope.md)).

A task runs outside any phase and outside any iteration, so it changes the `World` directly, like an event handler. A system that schedules tasks takes a `Tasks` parameter; allocating a task handle, like spawning an entity, makes that system run alone in its phase, so handles come out in the same order on any number of threads ([Parallel systems](parallel-systems.md)).

## What a task carries

In C++, a task is a plain function pointer and a small payload: a trivially copyable struct, up to 32 bytes, copied into the task when it is scheduled. It is the same "function plus data" shape as a system or a handler, and a pointer is a valid payload when the data lives elsewhere. A task that refers to an entity carries its handle and checks that it is still alive when it runs: the entity may have died while the task waited. When the payload owns something, such as an index into the game's own pool, a discard function releases it if the task leaves the queue without its last run: cancelled, cleared by a state change, or dropped with the `Engine`.

In TypeScript, a task is a closure, so it needs no payload and no discard.

## A task or a timer component

A countdown stored in a component is the other way to wait. The two answer different needs.

| | A scheduled task | A timer in a component |
|---|---|---|
| Fits | one event in time for the game as a whole: the next wave, the end of a round, a delayed message | a delay per entity: a weapon cooldown, a status that wears off, a projectile's lifetime |
| Cost | one entry in a queue; nothing runs until it is due | a field per entity and a system that decrements it every step |
| Many at once | one queue entry and one function call per entity | one query visits every timer in one loop over a column |
| Clean-up | cancel it, or scope it to a machine | dies with its entity |
| Save | not saved: `save` stops while a task is pending | saved with the entity, like any component |
| Inspector | not visible | visible and editable |

The save row often decides. A game that can be saved in the middle of a round keeps its round timer in a `.oly` component or resource, so the restored game continues the countdown, and uses tasks for what can be rebuilt or does not outlive the moment ([Save and reflection](save-and-reflection.md)).

## See also

- [Schedule](../reference/contract/schedule.md), [Schedule in C++](../reference/cpp/schedule.md)
- [Spawn every N seconds](../how-to/gameplay/spawn-every-n-seconds.md), [Ability with a cooldown](../how-to/gameplay/ability-with-a-cooldown.md), [Round timer](../how-to/gameplay/round-timer.md)
