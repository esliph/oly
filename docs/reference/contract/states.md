# States

[Reference](../../README.md#reference) · Why: [States and scope](../../explanation/states-and-scope.md)

How a machine changes state, in which order its hooks run, which systems and handlers run in a state, and what the scope of a machine cleans. The calls: [States in C++](../cpp/states.md), [States in TypeScript](../typescript/states.md).

## One state per machine

- A machine is in one of its states, or in none while it is not active. It has no stack; the most states it may declare: [Limits](../limits.md).
- A state is its machine and its index, the order of the state in the machine's declaration.
- An `Engine` uses the machines it declares. Requesting, reading, restricting to or scoping to a machine it did not declare is a contract error. Machines are declared, and sub-machines bound, before the first `frame` call.
- A root machine, one bound under no state, starts in its first state in the first `frame` call ([The loop](loop.md#the-first-frame)).

## Sub-machines

- A machine bound under a state of another machine, its parent, is active only while the parent is in that state. It starts in its first state when the parent enters that state, and stops when the parent leaves it.
- A machine may be bound under several states of one parent; it restarts when the parent moves between two of them.
- A machine bound under states of two parents, and machines bound in a cycle, are first-frame errors.

## When a change applies

- A request names a state. It applies in stage 5 of the fixed step ([The loop](loop.md#the-fixed-step)), paused or not. The last request to one machine before stage 5 wins.
- In stage 5 the requests apply parent first, children after. A request to a machine that is not active, or that stops, starts or restarts in the same stage 5, is discarded.
- A request for the state the machine is in is a full change: exit hooks, clean-up and enter hooks run again.
- A request made in a state hook, or in a handler of the dispatch that follows the changes, applies in stage 5 of the next step.
- A request made before the first `frame` call applies in stage 5 of the first step, as a change from the first state.
- The state a system, handler, task or hook reads changes only in stage 5. `StepInfo` holds the states at the start of the phase.

## The order of a change

A change of machine `M` from state `a` to state `b`:

1. The machines bound under `a` stop, each in this same order: its own sub-machines stop first, then its exit hooks run, then its scope is cleaned.
2. The `onExit` hooks of `a` run, in registration order. `M` is still in `a`.
3. The scope of `M` is cleaned ([Scope and clean-up](#scope-and-clean-up)).
4. `M` is in `b`. The `onEnter` hooks of `b` run, in registration order.
5. The machines bound under `b` start in their first state, each with its `onEnter` hooks, then its own sub-machines.

When every request of the step has applied and at least one machine changed, the events the hooks emitted are dispatched, in the same step ([Events](events.md#when-events-are-dispatched)).

- A hook runs outside any iteration; its structural changes are direct. It emits events, schedules tasks and requests states; it registers nothing.
- `fromState` is the state left and `toState` the state entered. On a start, `fromState` has no index (`NoStateIndex`); on a stop, `toState` has none.

## Systems and handlers restricted to states

| Restriction | Runs |
|---|---|
| none | always, in every state and while machines are not active |
| states of one machine | while that machine is in one of them (OR) |
| states of several machines | while each named machine is in one of its listed states (AND across machines) |

- A machine that is not active makes a restricted system or handler not run.
- A restriction applies in every phase, the frame and rebuild phases included.
- A restriction changes outside `frame` only, before or after the first call; inside `frame` it is a contract error.
- Two systems of one phase restricted to states that never coincide need no order between them ([Conflicts](parallel.md#conflicts)).
- A change after the first `frame` that lets two such systems run in one state stops the next `frame` before any system, with the conflict and `a state restriction changed`. With asserts off `frame` throws. Every later `frame` does the same until the restriction is corrected. Exchanging the states of the two systems between two frames is not a conflict. On `web` the failure is terminal, as one at registration is: destroy the `Engine` ([`olyEngineFrame`](../c-api.md#olyengineframe)).

## Scope and clean-up

- An entity or a task is born unscoped: it stays until the game destroys or cancels it.
- `scopeTo(entity, machine)` and `scopeTo(task, machine)` tie it to one machine. The machine must be declared and active; a direct `scopeTo` also needs a live entity. Otherwise it is a contract error.
- In a system, `scopeTo` is deferred like `add`: the entity is scoped from the flush that ends the phase, and a system checks that the machine is active when it runs. In a handler, a task or a hook it is direct.
- When the machine changes state, to the same state too, or stops, the clean-up destroys every entity scoped to it, running their on remove observers, then cancels every task scoped to it, running their discard.
- A change of one machine leaves what is scoped to another machine alone. A sub-machine cleans its own scope when it stops.
- What an `onExit` hook scopes to its machine is cleaned in the same change. What an `onEnter` hook scopes belongs to the new state.
- An entity carries its scope as a tag component, `<namespace>::<machine>#scope`; a save keeps it ([Save and restore](save-and-restore.md#what-a-save-holds)).
- Two `Engine`s over one `World` share the scope tag of a machine: a change in one cleans the entities the other scoped to that machine.
