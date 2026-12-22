# Events

[Reference](../../README.md#reference) · Why: [Events](../../explanation/events.md)

When an event reaches its handlers, in which order, and what a handler may do. The calls: [Events in C++](../cpp/events.md), [Events in TypeScript](../typescript/events.md).

## Batches

- A handler is called once per round with the batch of its event type: every event of that type emitted since the previous round, in emission order.
- The batch is the same for every handler of the type in that round, and it does not change while they run.
- The batch is valid only during the handler call.
- An event that no handler takes is discarded when its round ends.

The order inside one batch is the order of emission, with one rule for systems: the events of the systems of one phase join the queue when the phase ends, system by system in dispatch order, each in the order it emitted them. The events of a parallel query join its system's in block order ([Parallel systems](parallel.md#the-same-result-on-any-thread-count)).

## Handlers change the world directly

- Handlers run after the phases, outside any iteration. Their structural changes are direct ([Changes and validity](changes.md#direct-and-deferred-changes)).
- An entity an event names may be dead when the handler reads it: a handler before it, a system or another event may have destroyed it.

## No deduplication

The engine delivers every event emitted. Two equal events in one round reach the handlers twice.

## Handler order

- Between types: the order in which the types were declared, which for a schema is the event order of the merged schema ([Schema](schema.md#the-order-of-the-merged-schema)). Each round runs the handlers of the first type, then of the second, and so on.
- Between handlers of one type: registration order, whatever the language each was written in.

## Rounds

- A round takes every pending event and dispatches it. An event emitted during a round, of any type, waits for the next round.
- Rounds repeat until no event is pending.
- The rounds of one step, those of stage 4 and those after a state change in stage 5 together, are limited by `maxEventRounds` (16 by default). Needing one more round is a contract error that names the pending event types.

## When events are dispatched

| Emitted from | Dispatched |
|---|---|
| a task (stage 2) | in the first round of stage 4 of the same step |
| a system of a fixed-step phase | in the first round of stage 4 of the same step |
| a handler | in the next round of the same step |
| a state hook of a change in stage 5 | in the rounds that follow the changes of stage 5, in the same step |
| a state hook of the first frame (a root machine starts) | in stage 4 of the first step |
| a system of an extraction phase (`Extract`) | in stage 4 of the next step |
| outside `frame` (the code that owns the `Engine`) | in stage 4 of the next step |

An event waits as long as no step runs: in a frame with no whole step, while hidden. A pending event makes `save` a contract error ([Save and restore](save-and-restore.md#when-save-may-be-called)).

## Handlers and states

A handler restricted to states runs only while its states are active ([States](states.md#systems-and-handlers-restricted-to-states)). States do not change during a round. It is skipped, not delayed: the batch goes to the other handlers.
