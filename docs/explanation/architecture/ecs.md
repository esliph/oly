# `ecs`: the archetype ECS

[Docs](../../README.md#explanation) · [Oly architecture](README.md)

Code in `engine/runtime/ecs/`. The requirements (`R-*`), invariants (`I-*`) and performance targets (`NF-*`) are in the ECS spec, `docs/superpowers/specs/2026-10-16-ecs-archetype-spec.md`, which is the requirement in force; a later phase changes one only through its own spec. The behaviour a game relies on is in [Changes and validity](../../reference/contract/changes.md); why the model is shaped this way is in [The ECS model](../ecs-model.md).

## Layers

```
component → entity → detail/table → detail/archetype → query / command_buffer → world
```

Each layer uses only the ones below it. Public headers: `world`, `entity`, `component`, `query`, `query_by_id`, `command_buffer`, `observer`, `resource`, `snapshot` and `diagnostics`. Everything else lives in `detail/`: `Table`, `Archetype`, `EntityStore`, the query cache, the command plan, the observer registry, the implication table and the test accessors.

| Layer | Responsibility |
|---|---|
| `component` | `componentId<T>()` gives dense per-process ids. `TypeInfo` holds size, alignment, whether the type is trivial (`memcpy` path) or a tag (size 0, no column), move and destroy pointers, and the stable id of a schema type. |
| `entity` | `Entity` = 32-bit index + 32-bit generation. `EntityStore` holds the records and the free index list. It sits below the `World` so the `CommandBuffer` can reserve indices without knowing the `World`. |
| `detail/table` | SoA storage: one `count` and `capacity` for all columns, each column aligned to 64 B, ×2 growth. It does not know about alive entities, records or queries. `pushUninit` leaves a dead row; `fillHole(r)` does a swap-remove and returns the displaced entity. |
| `detail/archetype` | Owns a `Table`. Holds `signature` (with the tags) and `columnTypes` (only components with data); mixing the two up is the classic source of a wrong column. Memoized `±ComponentId` edges carry the precomputed `sourceToDestination` column mapping. An `Archetype*` is stable until a collection removes the archetype: a table that becomes empty enters the idle list with the collection count, and `collectArchetypes` removes the ones still empty after K collections (R-AR-1). The next archetype created reuses the lowest removed id, and every query keeps its matched tables sorted by id, so a query visits tables in ascending id, an order that depends only on the `World`'s state. |
| `query` | `Query<Ts...>` cached by the `World`, with incremental matching. `With<...>` and `Without<...>` filters are part of the cache key. `each`, `eachBlock`, `single`, `trySingle`, and the block interface the parallel query uses (`collectBlocks`, `eachIn`). |
| `query_by_id` | `QueryById`: the same query, type-erased through `ComponentId` lists (`read`, `write`, `with`, `without`). It is what `capi` and the TS client use. |
| `command_buffer` | Records deferred structural changes. `spawn()` reserves the index immediately. `flush` groups by entity and makes a single transition per entity to the final archetype. `append` moves one buffer's commands to the end of another, which is how per-system buffers join the phase's. |
| `world` | Sole owner of the records and the only one that calls `fillHole`, so fixing the record of the displaced entity lives in one place. |
| `diagnostics` | Free functions: `checkInvariants`, `stats`, `signatureLookupCount`, `archetypeCount`, `archetypeRemovalCount`. |

## `World` indices

- The records (through `EntityStore`): `Entity.index → (archetype, row, generation)`.
- `bySignature_`: signature → archetype. Only consulted on the first transition to an archetype.
- `componentIndex_[componentId]`: the archetypes that have the component, and its column in each. `has`, `get` and query creation use this index, without scanning every archetype.

The two indices only change in `findOrCreate`, which also offers the new archetype to the existing queries.

## Operation costs

| Operation | Cost |
|---|---|
| `get<T>(entity)` | 3 indirections: record, `componentIndex_`, column |
| `add`/`remove` with cached edge | O(k) (k = components of the entity), zero allocations and zero hash lookups |
| first transition to an archetype | O(k) + signature hash |
| `query<Ts...>()` | O(archetypes with the rarest component) the first time; O(1) after |
| `flush` | O(Σk), one transition per affected entity |

## Templates and `ById`

The templates in `world.hpp` are thin and delegate to non-template functions by `ComponentId` in `world.cpp` (`addById`, `removeById` and the others), which reduces compile time and binary size. The hot path (`get<T>`, `Query::each`, `eachBlock`) does **not** delegate: it stays inline, because an indirection there would affect the NF-P1 and NF-P2 targets ([Benchmark results](../../reference/benchmarks/README.md)).

## Iteration and structural changes

- `each`, `eachBlock` and a parallel query take an `IterationGuard` on `iterating_`. A direct structural change with `iterating_ > 0` is a contract violation. The counter is atomic (relaxed): the queries of a phase may run on several threads at once, and the frame thread reads the counter only after the pool's join. I-11 keeps its meaning: zero outside an iteration and outside an observer.
- Changes during iteration go through a `CommandBuffer`.
- `QueryById::iterate()` returns a move-only RAII `QueryIteration`, with block descriptors from a pool per nesting level. There is no per-iteration allocation after warm-up.
- A parallel query cuts the matched tables into `RowBlock`s with `collectBlocks`: tables in matched order, rows in order, never two tables in one block. The `app` layer hands the blocks to threads ([Jobs](jobs.md)).

## `CommandBuffer`

- The buffer is its own block aligned to 64 B. When it grows, it relocates each payload through the `TypeInfo`, because copying the bytes of a non-trivial type (a `std::string` with SSO, for example) would be undefined behaviour.
- The flush coalesces the commands of each entity (R-CB-4): the net change decides the destination archetype and which observers run. A repeated `destroy` is ignored, because two systems or two rows may pick the same entity without seeing each other. An `add` or a `remove` after `destroy` in a buffer the game owns is a contract violation; in the `World`'s own buffers that observers record into it is ignored, because independent observers cannot see each other's commands.
- A direct `destroy` of an entity with pending commands is resolved by the generation: the flush sees the stale handle and ignores its commands.

## Observers and implied components

- **Observers** (`onAdd<T>`, `onRemove<T>`, `observeById`, `removeObserver`) live in a cold `detail::ObserverRegistry` in the `World`: lists per `ComponentId` and kind, and a mask per component. The hot path reads one byte: `Edge::work` (observer bits for what the edge adds or removes, plus `InitializesImplied` when the edge has implied columns to value-initialize) and `Archetype::observed` (observer bits over its whole signature, for `destroy` and `spawn<Ts...>`). The bytes are set when the edge or archetype is created and their observer bits recomputed over all of them when an observer is registered or removed. Jump edges keep `work == 0` and no implied columns: the flush memo computes the lists of components to notify and to value-initialize once per (source, operations).
- Observers run under the iteration lock (`IterationGuard` on `iterating_`), so a direct structural change inside one fails the same assert as inside `each`. They record structure in a `World`-owned `CommandBuffer`; the triggering operation applies it before it returns (`applyDeferred`, which swaps two buffers until nothing is pending).
- The flush runs on remove before each entity's transition and queues on add until after the last transition (R-OB-7), so an on add observer sees the world as the whole buffer left it.
- **Implied components** (`imply<T, Implied>`) live in `detail::ImplicationTable`. `resolve(source, changed)` is the one signature resolver: `edgeFor`, `spawn<Ts...>` and the flush memo call it, so the three paths cannot disagree. An add edge stores the destination columns to value-initialize (`initializedColumns`), so a cached transition with an implication still does no lookup. R-IM-4 is asserted where the edge is built, once per (archetype, component).

## Resources

- `detail::ResourceStore` keeps one slot per `ResourceId` and the insertion order, which its destructor walks backwards. It is the `World`'s last member, so resources are destroyed first, while the rest of the `World` is intact. I-14 checks that each occupied slot has a destroy function and appears in the order exactly once.
- A second `insertResource` of a type is a contract violation. Without asserts the store refuses the second object: the first one stays at its address, and `insertResource` destroys the new value and returns the first, so nothing leaks or is destroyed twice.

## Image and restore

- `World::image()` builds a `WorldImage` (`oly/ecs/snapshot.hpp`): the generations (copied: `EntityRecord` keeps them beside the row), the free list and, the number of archetype slots and the collection count, and, per live archetype in ascending id, its id, the signature, the entities, one pointer per data column and, for an empty table, the collection count when it became empty. The ids below the slot count that no archetype holds are the free ones, reused lowest first, so they need no list of their own. It describes tables only; sparse storage would add to it and write a new format version.
- `World::restore(image)` needs a `World` that never held an entity. It creates the archetypes at their ids through `createArchetype`, rebuilds the free ids and the idle list from the empty slots and the marks, so a restored `World` removes and reuses ids like the original, and the component index, the observed flags and the cached queries are updated as for any archetype, appends each archetype's rows with one `memcpy` per column (`Table::appendBlock`), and writes the records last. It runs no observer, and `checkInvariants` holds afterwards.
- Every input of `restore` is checked before the first write (`OLY_ASSERT`): the first archetype is the empty one, the archetype ids are ascending and below the slot count, no two archetypes share a signature, every component is trivially copyable, every entity matches its generation, and every slot is alive, free or retired. `image()` refuses a reserved entity: commands are flushed between frames.
- `restore` marks every restored row, in every column, with the `World`'s change tick, so a `Changed<T>` reader sees all of them in its first run.
- The save format, the type table and the tolerant load live in `app` ([`app`: the `Engine`](app.md#save-and-restore)).

## Correctness

- `checkInvariants` (I-1 to I-16), the fuzz against a model and `LifeCounter` are described in [Build, tests and tools](build-and-tests.md#tests).
- When changing structural logic, keep `checkInvariants` covering what changed, including the `QueryById` caches (which go into `checkQueries`), and run the `spec-conformance-reviewer` and `perf-reviewer` agents.
- Test-only hooks (`flushSequential`, `setGeneration`, `CommandBuffer::forEach`) live in `detail/test_access.hpp` (`WorldTestAccess`, `EntityStoreTestAccess`, `CommandBufferTestAccess`). The public classes have nothing "for testing".
