# Cost model

[Docs](../README.md#explanation)

Oly is built around one cheap operation: a query walking columns of components that sit next to each other in memory ([The ECS model](ecs-model.md)). Most of what makes a game slow is something else: moving entities between tables, scattering them over many small tables, or paying for checks and threads where they do not help. This page explains where the costs come from, so a game can choose its data with them in mind. The measured numbers are in [Benchmark results](../reference/benchmarks/README.md); the techniques are in [Keep the hot path fast](../how-to/keep-the-hot-path-fast.md).

## Reading and writing fields

Writing a field changes bytes in place. Reading through a query is a walk over contiguous memory. Reading one component of one entity by handle (`get`, or a `Lookup` parameter) costs three indirections: the entity's record, the component's column in that archetype, the row. That is cheap once and expensive in a loop over thousands of entities, where a query over the same data would visit the rows in order instead.

## Churn: entities that move between tables

Every `add` or `remove` that changes an entity's set of components moves it to another table and copies every component it has. With a cached edge, the move does no hashing and no allocation, but the copies remain, and they grow with the number of components the entity carries. Doing it to many entities every step costs far more than writing a field.

This decides between a tag and a field for state that changes:

| The state changes | Store it as | Because |
|---|---|---|
| often, such as every use of an ability | a field (`u8 active`) | a field write never moves the entity |
| rarely, such as an invulnerability that starts once per hit | a tag (`tag Invulnerable`) | a query filters it with no per-row test, and the move is paid once |

Inside a system, the changes of one phase are flushed together, and the flush merges the commands of each entity, so an entity that gains three components in a phase moves once. The flush itself is not free: at 100 000 entities the command buffer is read cold, and the ECS's goal of a flush at least twice as fast as the same adds made directly is not met there.

Storage for tags that toggle often without moving the entity is planned for phase 4 of the [roadmap](../superpowers/specs/2026-11-24-aaa-roadmap-design.md).

## Fragmentation: many small tables

Each combination of components is one table. A game that gives entities of one kind many different combinations spreads them over many small tables. A query then visits many tables with a few rows each: `eachBlock` is called once per table with short spans, and the loop body has little room to vectorize.

A parallel query has the same limit. Its blocks never span two tables, so a table with fewer rows than a block is one block, and a phase of many tiny tables gives the threads little to share.

Fewer, fixed combinations per kind of entity keep tables large. `oly::ecs::stats(world)` reports the archetype count and a histogram of table sizes, which shows fragmentation directly ([Debug the world](../how-to/debug-the-world.md)). The `World` removes an archetype whose table has stayed empty for `archetypeIdleCollections` fixed steps (60 by default, 0 never removes), so a game that keeps creating new combinations keeps a bounded number of archetypes and column bytes; a combination that empties and refills within that time is kept.

## Threads

Running the systems of a phase side by side, and splitting a large query across threads, pays when there is enough work to share. Waking the pool's threads and joining them at the end of the phase has a cost of its own, and for a small step it is larger than the work. Measured on the roadmap's validation game in phase 3, against the same scenario on one thread of the phase 0 engine, a step with 100 000 moving entities took 0.29 times as long on 8 threads, while a step with 1 000 took 2.2 times as long: slower than on one thread ([Benchmark results](../reference/benchmarks/README.md)).

The thread count is a setting of the `Engine`: `EngineConfig` defaults to one thread, and the desktop host's `Game` asks for every core of the machine. A system splits a query across threads only when it calls `eachParallel`; `each` stays serial. Some systems always run alone: a system that takes `Commands` or `Tasks`, and an exclusive system that takes the whole `World` ([Parallel systems](parallel-systems.md)). A phase full of them gets no help from threads.

## Debug and release

Game builds are `Debug` by default, and `OLY_ASSERT` is on in them. A contract violation (a direct structural change during an iteration, a stale handle passed to `destroy`, an undeclared event) stops the game with a message that names the operation, the entity and the type. In a release build the asserts are gone: the same violation is not checked, and what happens next is undefined.

So tests and development run in `Debug`, and `--release` exists to measure. Measuring a `Debug` build measures the checks, which can hide or invert a difference between two designs.

## See also

- [Keep the hot path fast](../how-to/keep-the-hot-path-fast.md), [Debug the world](../how-to/debug-the-world.md)
- [Web boundary](web-boundary.md): the cost of crossing into WASM
- [Known limitations](../reference/limits.md)
