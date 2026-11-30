# States

[← Schedule](schedule.md) · [Concepts](README.md) · Next: [Performance →](performance.md)

States split the game into screens or modes: `menu`, `playing`, `gameOver`. Each state can turn systems and handlers on or off, run code on entry and exit, and — the best part — **clean up after itself**.

## One state at a time

The schema declares state machines (`machine game { menu, playing, gameOver }`, see [Schema](schema.md)). A machine is in one state at a time, and the declaration order gives each state its index in the machine.

A machine has at most 32 states, and there is no stack. A machine may be bound under a state of another machine, its parent: it exists only while the parent is in that state, starting in its first state when the parent enters it and stopping when the parent leaves it. A machine bound under no state is a root, and it starts in its first state on the first frame, so a game that wants another first state requests it before the first frame and moves there in step 5 of the first step. A machine that is not active has **no state**. A machine has one parent, and the bindings form no cycle: the first `frame` stops otherwise. The calls: [Declare and start](../../reference/cpp/states.md#declare-and-start).

TypeScript: [Declare and start](../../reference/typescript/states.md#declare-and-start).

## When a state changes

A system, handler, task or hook **requests** a state. The request does not change the state at once. The change happens at **step 5** of the fixed step, after the phases and events. If several requests to one machine arrive in one step, the **last one wins**; the requests of one step apply parent first, and a request to a machine that stops in the same step is discarded. State changes happen even while paused.

Requesting the state that is already active is a full change too: it runs `onExit`, the clean-up and `onEnter` again. Use it to restart a round.

The change runs in this order:

1. `onExit` hooks of the old state, in registration order; the machines bound under it stop first, deepest first, each running its own `onExit` hooks;
2. **scope clean-up** (below);
3. the state becomes the new one;
4. `onEnter` hooks of the new state, in registration order; then the machines bound under it start, each in its first state;
5. events emitted by the hooks are dispatched.

A machine bound under two states of its parent restarts when the parent moves from one to the other.

A request made inside a hook takes effect in the next step. A hook can emit events, schedule tasks and make direct structural changes, but cannot register anything. The calls: [Change state](../../reference/cpp/states.md#change-state) and [Enter and exit hooks](../../reference/cpp/states.md#enter-and-exit-hooks).

TypeScript: [Change state](../../reference/typescript/states.md#change-state) and [Enter and exit hooks](../../reference/typescript/states.md#enter-and-exit-hooks).

## Run only in some states

A system or a handler can be restricted to a list of states:

- No restriction: it runs in every state, and also while a machine is not active.
- With a restriction: it runs only in the listed states. The states listed for one machine are an OR, and the machines listed are an AND; a machine that is not active makes it not run.
- It works in every phase, Render included.

The calls: [Run only in some states](../../reference/cpp/states.md#run-only-in-some-states).

TypeScript: [Run only in some states](../../reference/typescript/states.md#run-only-in-some-states).

## Scope: automatic clean-up

Everything is born unscoped: an entity from `Commands::spawn`, `context.spawn` or `world.spawn`, and a task from `schedule().after` or `schedule().every`, stays until the game destroys or cancels it. Scoping is explicit and names a machine:

- `scopeTo(entity, machine)` on `Commands` or on a direct context, in a system, handler, task or hook;
- `schedule().scopeTo(task, machine)` for a pending task ([Schedule](schedule.md#pause-states-and-recovery)).

When the machine changes state (also to the state it is in), or stops because its parent left the state it is bound under, the engine destroys the entities scoped to it and cancels the tasks scoped to it, running their discard. So "play again" needs **no reset code**: an `onEnter` that scopes the player, the enemies and the wave timer to the machine removes them when the machine leaves `playing`. A change of another machine leaves them alone, and a sub-machine cleans its own scope when it stops.

What `onExit` scopes is cleaned in the same change. What `onEnter` scopes belongs to the new state, until the machine changes again.

TypeScript: [Scope: automatic clean-up](../../reference/typescript/states.md#scope-automatic-clean-up).

### Scope to a machine

The machine must be declared and active when `scopeTo` runs, and an entity must be alive in a direct context. In a system, `scopeTo` is deferred to the end of the phase, like `add`; in hooks, handlers and tasks it is direct. Something scoped to a machine that stays active is never cleaned, and something that exists for the whole game needs no call. The calls: [Scope to a machine](../../reference/cpp/states.md#scope-to-a-machine).

TypeScript: [Scope to a machine](../../reference/typescript/states.md#scope-to-a-machine).

## API

- C++: [States in C++](../../reference/cpp/states.md)
- TypeScript: [States in TypeScript](../../reference/typescript/states.md)

A menu, a round and a game over screen, put together: [Menu → playing → game over](../../how-to/gameplay-recipes.md#menu--playing--game-over).

## Next

[Performance](performance.md): keep the hot path fast.
