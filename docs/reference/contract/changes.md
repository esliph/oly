# Changes and validity

[Reference](../../README.md#reference) · Why: [The ECS model](../../explanation/ecs-model.md)

When a change to the `World` takes effect, how deferred changes combine, what a handle and a reference stay valid for, and what runs when components come and go. The calls: [World and entities in C++](../cpp/world-and-entities.md), [World and entities in TypeScript](../typescript/world-and-entities.md).

A **structural change** is a `spawn`, a `destroy`, an `add` or a `remove`. Writing a field through a reference from `get`, `tryGet` or a query is not structural: it changes the value at once, for every reader.

## Direct and deferred changes

A direct change takes effect inside the call. A deferred change is recorded and applied by a later flush.

| Where the code runs | Changes | Applied | `isAlive` right after `destroy` | A dead or stale handle |
|---|---|---|---|---|
| the `World`, where you own it | direct | in the call | `false` | contract error |
| a handler, a task or a state hook (its context) | direct | in the call | `false` | contract error |
| an exclusive system (`ecs::World&`) | direct | in the call | `false` | contract error |
| a system (`Commands`) | deferred | at the flush that ends its phase | `true` until the flush | ignored at the flush |
| a block of a parallel query (`BlockCommands`) | deferred, no `spawn` | at the flush that ends its phase | `true` until the flush | ignored at the flush |
| a `CommandBuffer` you own | deferred | at `World::flush` | `true` until the flush | ignored at the flush |
| an observer (`ObserverContext::commands`) | deferred | before the call that ran the observer returns | `true` until then | ignored |

- A direct `destroy`, `add` or `remove` of a dead entity is a contract error. A direct `remove` of a component the entity lacks does nothing.
- A deferred `spawn` returns the handle at once. Later commands may use it; the entity is alive from the flush on.
- The flush that ends a phase applies the commands of every system of the phase, in dispatch order. A system does not see the deferred changes of the systems before it in its phase; a system of a later phase does.
- `add` of a component the entity has assigns the new value.

## How deferred changes combine

A flush applies the commands of each entity as one change, the net change, with one move of the entity:

- For each component, the last command wins: `add` then `remove` removes it, `remove` then `add` adds it, and repeated `add`s keep the last value.
- `destroy` drops the commands recorded before it for that entity.
- A `destroy` of an entity already destroyed by the commands of the same flush is ignored, so two systems or two rows may destroy the same entity. On remove observers run once.
- An `add` or a `remove` for an entity after its `destroy`, in the commands of one flush, is a contract error. In the phase's flush, the commands of all its systems count as one buffer. The commands that observers record ignore it instead.
- A command for a handle that is dead when the flush runs is ignored.

## Entity handles

- An `Entity` is an index and a generation. When an entity dies, its index is reused later with a higher generation, and the old handle stays dead: `isAlive` is `false` for it.
- `NullEntity` names no entity and is never alive.
- The `Entity` is the only handle that stays valid across structural changes. A handle stored in a component, a resource, an event or a task payload may be dead when it is read.

## What stays valid

| What | Valid until |
|---|---|
| an `Entity` | always; `isAlive` tells whether the entity lives |
| a reference or pointer from `get`, `tryGet` or `Lookup` | the next structural change of the `World` |
| the references and spans a query callback receives | the end of that callback call |
| the row of `single` or `trySingle` | the next structural change of the `World` |
| a query object | the end of the `World` |
| a resource | the end of the `World`: its address never changes |
| a handler's batch of events | the end of the handler call |
| a context (handler, task, state hook, observer) | the end of the call it was passed to |
| the outputs of a parallel query | the next parallel query of the same system |

## Rules while a query iterates

While a query iterates (`each`, `eachBlock`, the blocks of a parallel query), and while an observer runs, the `World` counts as iterating:

- A direct structural change and a `flush` are contract errors. Use the deferred commands of the system, or record into a `CommandBuffer` and flush after the loop.
- Registering or removing an observer, and declaring an implication, are contract errors.
- Reading and writing values is allowed.

## Change ticks

Every row keeps one [change tick](../glossary.md#the-world-and-entities) per data component: the tick at which that component last changed. A filter `Changed<T>` keeps the rows whose `T` changed after a given tick.

| Access | Marks |
|---|---|
| a row enters a table: `spawn`, an `add` or `remove` that moves the entity, `restore` | every component of the row |
| a mutable iteration: `T` in a query, not `const T` | the `T` of every row it visits, before the callback |
| `get<T>`, `tryGet<T>`, `getById`, the non-`const` `tryGetById`, `Lookup<T>::get` and `tryGet` | that component |
| `QueryById` | its write columns |
| `olyComponentGet`, and so a TypeScript `world.set` | that component |
| `olyQueryBegin` | the write columns of every block, at the call |
| `get<const T>`, `tryGet<const T>`, the `const` `tryGetById`, `Lookup<const T>`, a `const T` column, a read column of `olyQueryBegin`, `olyComponentGetConst`, and so a TypeScript `world.get` | nothing |

- A mutable access marks whether or not it writes: it can report an extra change, never miss one.
- A write through a pointer kept after the access that returned it is not marked again.
- Outside a system, an access marks with the `World`'s change tick. A new `World` starts at 1.

### The ticks of a system

- Before each segment of a phase (the systems that may run side by side, or one system that runs alone), the `Engine` reserves one tick per system of the segment, in dispatch order, and one more after it.
- A system marks with its own tick: its `Query` and its `Lookup`. An exclusive system runs alone, so the `World`'s change tick is its tick and its writes through `ecs::World&` carry it.
- A system keeps the tick of its last run, 0 before its first run. In its `Query`, `Changed<T>` means changed since that run, and so does `Lookup<T>::changed`. Its first run sees every row.
- A system never sees its own writes in its next run, except the writes it makes through `Commands`: the `Engine` applies them at the end of the phase, with the `World`'s change tick, which is above the tick of every system of the phase. A system that did not run (a state condition, a pause) sees, in its next run, every write since it last ran.
- A handler, a hook, a task and an observer mark with the `World`'s change tick at that moment.
- The ticks follow the dispatch order, not the thread count: they are the same on 1 and on 8 threads.

## When observers run

An observer runs when an entity gains (on add) or loses (on remove) a component, on every path that changes the `World`: a direct call, a flush and the scope clean-up of a machine. A restore runs no observer.

| Change | What runs |
|---|---|
| `add` of a component the entity lacks, `spawn` with components | on add, after the value is in place |
| `remove` | on remove, before the component leaves |
| `destroy` | on remove, for every observed component of the entity, before it dies |
| `add` of a data component the entity has | on remove with the old value, then on add with the new value |
| `add` of a tag the entity has | nothing |
| a write through `get`, `tryGet` or a query | nothing |

- In a flush, observers see the net change of each entity: an `add` followed by a `remove` runs nothing, and repeated `add`s run one on add with the last value. On remove runs before each entity's change; on add runs after every entity of the flush changed.
- Observers of one component and one kind run in registration order.
- An observer changes structure only through its `commands()`. The `World` applies those commands right after the change that ran the observer, before that call returns, and repeats until nothing is pending. Observers that always record more commands never stop.
- When an observer throws, the change stops where it was, and the commands its observers recorded are dropped.

## Implied components

`imply<T, Implied>` makes `Implied` come with `T`:

- Adding `T` adds `Implied` in the same change, value-initialized, with its on add observers. In a direct `add`, the observers of `T` run first.
- An entity that already has `Implied` keeps its value.
- Removing `T` removes `Implied` once no component that implies it is left, even when the game added `Implied` itself.
- Implications are transitive; a cycle makes its components always come together.
- In a flush, the net change decides: an implied component the entity has before and after keeps its value and runs no observer, and a component the flush adds stays even when the same flush removes its implier.
- An implication registers before any entity has `T`; removing `Implied` while an implier stays is a contract error.
