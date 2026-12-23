# Parallel systems

[Reference](../../README.md#reference) · Why: [Parallel systems](../../explanation/parallel-systems.md)

What a system declares through its parameters, which systems of a phase must be ordered, which run side by side on the `Engine`'s threads, and the rules of a parallel query. The calls: [Engine and systems in C++](../cpp/engine-and-systems.md#system-parameters), [Queries in C++](../cpp/queries.md#iterate-in-parallel). To use them: [Run systems in parallel](../../how-to/run-systems-in-parallel.md).

## Declared access

A system declares what it reads and writes through the types of its parameters. The engine orders, checks and runs systems from this declared access alone.

| Parameter | Declares |
|---|---|
| `Query<Ts...>` | a read of each `const T`, a write of each `T`, a read of the `T` of `Changed<T>`; `With<...>` and `Without<...>` declare nothing |
| `Lookup<const T>`, `Lookup<T>` | a read, a write of component `T` |
| `Res<const T>`, `Res<T>` | a read, a write of resource `T`, the engine controls (`PauseRequest`, `ActionMap`, `Scheduler`) included |
| `StateRequest<M>` | a write of one resource per machine `M` |
| `Commands`, `Tasks` | no access; the system [runs alone](#systems-that-run-alone) |
| `Events<E>`, `const StepInfo&`, `const SystemInfo&` | nothing |
| `ecs::World&` | the system is exclusive |

- A write of a type replaces its read.
- A script system, one written in TypeScript, is exclusive.
- The engine sees only the parameters. A system that reaches data through a pointer kept in a resource, a global or a captured variable does what it did not declare, and nothing checks it.

## Conflicts

- Two systems of one phase conflict when no path of constraints orders them, both touch one component or one resource, and at least one of them writes it.
- Two reads never conflict.
- An exclusive system conflicts with every system of its phase that no path of constraints orders it with.
- A filter (`With`, `Without`) never makes two accesses disjoint, and `whilePaused` never exempts a pair.
- Two systems restricted to states of one machine with no state in common do not conflict: no phase runs both. One such machine is enough for systems restricted to several. States of two machines exempt nothing, even when one machine is bound under a state of the other. A constraint between the two systems still orders them ([Restrictions](states.md#systems-and-handlers-restricted-to-states)).
- Systems of two phases never conflict: a phase ends before the next one starts.
- Every conflict is a first-frame error, one line per pair and per type ([The loop](loop.md#the-first-frame)). The one later conflict is a [restriction change](states.md#systems-and-handlers-restricted-to-states) that lets an exempt pair run in one state.

## Threads

- `threadCount` is the number of threads that run the systems of a phase, the thread that calls `frame` included. 1, the default, runs everything on the calling thread. 0 is the number of cores the machine reports, or 1 when it reports none.
- The `Engine` starts its `threadCount - 1` worker threads when it is created and joins them when it is destroyed.
- A web build has one thread: a `threadCount` above 1 is a contract error there, and 0 means 1.
- Only the fixed-step and rebuild phases use the threads. The extraction and render phases (`Extract`, `Render`), the flushes, the observers, the scheduled tasks, the handlers and the state hooks run on the calling thread.
- In a fixed-step or rebuild phase, a system starts as soon as every system that a constraint puts before it has finished. Two systems that no path of constraints orders may run at the same time, on any thread.

## Systems that run alone

- A system that declares `Commands`, `Tasks` or `ecs::World&` runs alone, on the calling thread: every system before it in the phase's dispatch order has finished when it starts, and no system after it starts before it ends.
- Its parallel queries still use the threads.
- This is a rule of the scheduler, not an error: it needs no constraint.

## The same result on any thread count

- Each system records its deferred commands and its events into buffers of its own. When the phase ends, the `Engine` appends them to the phase's in dispatch order, then flushes once.
- Entity ids, task handles, the order of the events in a batch and the order of the rows in a table are the ones a single thread gives.
- A parallel query cuts its rows into the same blocks on any thread count, and joins what the blocks record in block order.

## Parallel queries

- `eachParallel` and `eachBlockParallel` exist only on the `Query` parameter of a system; on any other query they are a contract error.
- A block holds at most `ParallelBlockRows` (1024) rows of one table. Tables are never merged into one block. The blocks follow the tables in matched order and the rows in order, and their index is that order. The matched order is ascending archetype id, and a removed archetype's id is reused by the next one created, so the order is a function of the `World`'s state, not of when the query was created.
- In an extraction phase, with one thread, or with one block, the blocks run in block order on the thread that runs the system.
- The commands and events of each block join the system's own after the loop, in block order: after what the system recorded before the loop, and before what it records after it.
- The outputs of the blocks are read after the loop, in block order, each block's in the order of its output calls. They stay valid until the system's next parallel query.
- A block records commands on entities that exist (`add`, `remove`, `destroy`); it cannot `spawn`.
- A parallel query started inside a block of the same system is a contract error.
- The `World` counts as iterating during the loop ([Changes and validity](changes.md#rules-while-a-query-iterates)).

## The callback of a parallel query

The callback runs on several threads at once, and a build with asserts on checks only a part of the second rule:

- **It writes only the rows of its block**: through the references or spans it receives, or through a `Lookup<T>` on an entity of its block. A write to a resource, a captured variable or a row of another block is a data race and corrupts the result with no message.
- **It reads what its system declared, except a component its loop writes**, through the `Query` of the loop or through a `Lookup<T>`. Any other read of that component is a data race.
  - A component the `Query` of the loop iterates without `const` is read only through the reference or span the callback receives, its own row included.
  - A component the callback writes through a `Lookup<T>` is read only on the entities of its block.
  - `Lookup::has` is allowed on any entity.
  - To read a neighbour, copy the component into another one, or into a resource, before the loop ([Read a neighbour](../../how-to/run-systems-in-parallel.md#5-read-a-neighbour)).
  - Checked, in a debug build: inside the loop, `Lookup::get`, `tryGet` and `changed` of a component the `Query` of the loop iterates without `const`, and `each`, `eachBlock`, `single` and `trySingle` of another `Query` that iterates it or filters by its `Changed`, stop on `OLY_ASSERT` ([Errors](../errors.md#app-parallel-queries)). A release build does not check.
  - Never checked: a read of another block's entity, of a component the loop writes through a `Lookup<T>`; a read through `ecs::World&` or a kept pointer.
- **Every other effect goes through the block**: its commands, `emit` and `output`.
- **Every type it names is registered before the first `frame` call.** A component type and an event type register on their first use, in one table for the process that two threads cannot fill at once. A schema registers its own types; a type outside a schema is named once before the loop can run, for example `oly::ecs::componentId<T>()` in a plugin's `install`.

## Exceptions

- A system that throws, on any thread, starts no system after it in its phase; the systems already running finish. The first exception reaches the caller of `frame` ([The loop](loop.md#a-system-that-throws)).
- A block that throws starts no block after it; the blocks already running finish. The first exception leaves the parallel query, and the `World` stops counting as iterating.
