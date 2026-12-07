# Events

[Docs](../README.md#explanation)

An event is a small message, such as "this enemy died here". A system emits it; later in the same step, every handler of that event type reacts to it. The emitter does not know who listens. This page explains why handlers receive batches, why dispatch runs in rounds, why the engine leaves duplicates and destruction to the game, and when an event is the right tool.

What a game relies on (batches, rounds, order, when an event is dispatched) is in [Events](../reference/contract/events.md).

## Why batches

A handler is called once per batch: it receives every event of its type emitted since the last round, in emission order, and walks them in a loop. There is no call per event, not even in C++.

The first reason is the web boundary. The event queues live in the core's memory with the schema's layout, so a C++ system emits without crossing into JavaScript, and a TypeScript handler reads the whole batch through views, one crossing per batch instead of one per event ([Web boundary](web-boundary.md)). The second reason holds in C++ too: a handler that sees the whole batch can deal with all of it at once, for example add up the score of every death of the step before touching the score resource.

Events are not components. They have their own queues and never enter the `World`, so emitting one never makes a structural change, and a system can emit from inside a query loop, or from a block of a parallel query, at no structural cost.

## Why rounds

Dispatch runs after every phase of the step. Each **round** takes the events pending at its start and hands each type's batch to that type's handlers, type by type in declaration order. What a handler emits does not join the batch in progress, even when it is of the same type: it waits for the next round of the same step.

That rule keeps the batch a handler reads fixed while it runs. A batch that grew as handlers emitted would move in memory under the handler reading it, and a handler that emits the event it handles would never finish its own loop. With rounds, a chain of reactions (an enemy dies, a coin drops, the coin spawns an effect) still completes within the step, one round per link.

A chain that never ends is a bug, not a deep chain: A emits B, and B emits A. The engine counts the rounds of a step and stops at `maxEventRounds`, 16 by default, with a message that names the event types still pending.

## Handlers change the world directly

Handlers run outside any phase and outside any query iteration. Nothing is being visited, so nothing can move under a loop, and a handler's `spawn`, `destroy`, `add` and `remove` take effect at once. The handler after it sees the result.

The consequence is that an entity named in an event may already be dead when a handler reads it: an earlier handler of the same batch, an earlier batch or an earlier round may have destroyed it. Two bullets that hit the same enemy in one step report its death twice, and the engine delivers both.

The engine could deduplicate, or destroy the entity named in a death event on its own, but either choice would decide something that belongs to the game: whether two hits count twice, and when the entity stops being readable. Instead, the engine guarantees an order, and the game expresses its intent with it. Handlers that read the dying entity are registered before the one that destroys it, and every handler that changes structure checks `isAlive` first.

## Order

Between types, the order is the declaration order of events in the merged schema: each plugin's events in install order, then the game's. Between the handlers of one type, the order is registration order.

Systems are ordered by constraints and names ([The loop](the-loop.md#phases)); handlers are not yet, and neither are state hooks, scheduled tasks and observers. A plugin's install order can therefore move a plugin's handler relative to another plugin's. [Known limitations](../reference/limits.md) tracks it.

## Events and the other tools

An event is one way for two pieces of gameplay to talk. The others are data in the `World` and the engine's clock and states.

| The need | The tool | Why |
|---|---|---|
| several independent reactions to one fact, in this step | an event | the emitter does not know its readers, and every reaction runs before the step ends |
| something that happens after a delay or on a period | the [schedule](game-clock.md) | it waits on the game clock and stops with the pause |
| data that lasts across steps | a component or a resource | events are dropped at the end of the step |
| a mark for another system to process in a later phase | a tag, filtered by a query | the mark is visible to queries and to the conflict check |
| a change of screen or mode, with clean-up | a [state](states-and-scope.md) | the machine owns what it cleans up |

## See also

- [Events](../reference/contract/events.md), [Events in C++](../reference/cpp/events.md)
- [Health, damage and death](../how-to/gameplay/health-damage-and-death.md)
