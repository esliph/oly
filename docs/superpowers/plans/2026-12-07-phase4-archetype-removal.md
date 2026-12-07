# Phase 4 — archetype removal Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The `World` removes archetypes that stay empty for K collections, so a game that keeps making new component
combinations (row 14) keeps a bounded number of archetypes and column bytes, while saves still continue bit-equal and
queries visit tables in an order that depends only on the `World`'s state.

**Architecture:** An archetype whose table becomes empty records the collection counter and enters an idle list. A
collection, run by `Engine::runFixedStep` as its last act, advances the counter and removes every idle archetype that
is still empty after K collections: it clears its signature entry, component index entries, edges in both directions,
jump edges and query entries, then frees the slot, whose id the next created archetype reuses (lowest free id first).
Query matched lists stay sorted by `ArchetypeId`. The `WorldImage` and the save format carry the ids, the slot count,
the counter and the marks, so a restored `World` removes and reuses exactly like the original.

**Tech Stack:** C++20, doctest, CMake, Docker through `./spur`; TypeScript for the engine configuration.

**Spec:** `docs/superpowers/specs/2026-12-07-phase4-archetype-removal-design.md` (called *the design*). Read it before
any task. Background: the roadmap `docs/superpowers/specs/2026-11-24-aaa-roadmap-design.md` (row 14, rules 4, 5, 7) and
the ECS spec `docs/superpowers/specs/2026-10-16-ecs-archetype-spec.md` (R-AR-1, R-AR-3, invariants).

## Decisions this plan adds to the design

**[author decision]** unless marked otherwise. The names are the builder's (design §8); these are the ones every task
uses.

- **Names.** The scenario is `S8w` (`ScenarioId::S8w`, command-line name `S8w`). The `World` call is
  `void World::collectArchetypes(uint32_t idleCollections)`. The `EngineConfig` field is
  `uint32_t archetypeIdleCollections = 60`. The invariant is I-16. The harness flag is `--archetype-idle <n>`.
- **The mark is forgotten lazily, not on refill.** The design (§5.3) has an archetype forget its mark when it becomes
  non-empty. This plan does not touch the row-push path (`pushUninitialized`, the hot path of spawn, add and flush):
  the mark is written when a table becomes empty (after `fillHole` leaves `count() == 0`, and at creation), and a
  collection drops from the idle list any archetype it finds non-empty. Removal reads the mark only for an archetype that
  is empty at the collection, and every emptying rewrites it, so the archetypes removed are the same as with eager
  forgetting. I-16's third clause changes accordingly (below). The only cost on a hot path is one compare after
  `fillHole` in `moveEntity` and `destroyNotifying`.
- **Removal order is irrelevant by construction.** Freed ids are reused lowest first, matched lists are sorted by id,
  `componentIndex_` is sorted and `jumpEdges_` is a hash map. So the observable state after a collection does not depend
  on the idle list's order, and a restored `World` may rebuild that list in ascending id.
- **The image carries the slot count, not the free list.** With lowest-first reuse, the free ids are every id below
  the slot count that no live archetype holds, in ascending order: the list the design asks for (§5.5) is derived, not
  stored. `WorldImage::archetypeSlots` and `WorldImage::collections` are new; `ArchetypeImage` gains `id` and
  `emptySince`.
- **Edges into a removed archetype** are found through a back-reference list: `Archetype::edgeSources`, the archetypes
  holding a cached add or remove edge into it, each once. Filled where an edge is cached (cold), read on removal. The
  inverse through the archetype's own edges is wrong under implications (an add edge's target need not have the matching
  remove edge back), and a scan costs O(archetypes × edges) per removal. Jump edges are found by a scan of `jumpEdges_`:
  they come only from flushes that move a live entity between two archetypes in one jump, so the map stays small; the
  `perf-reviewer` checks it on S8w.
- **Removal count.** `WorldStats` gains `uint64_t archetypeRemovals` and `diagnostics.hpp` gains
  `uint64_t archetypeRemovalCount(const World&)`: the total since the `World` was created (not saved). S3's "zero
  removals in steady state" check (design §5.2) and the engine tests read it.
- **Save format version 2, and version 1 still reads.** The design (§5.5) says an image of the previous version
  restores. `save_format.hpp` says today that a build reads only the version it writes; this plan replaces that sentence:
  a build reads versions 1 and 2 and writes 2. A version 1 save restores with ids in listed order, slot count equal to
  the archetype count, counter 0 and every mark 0.
- **Restore across a schema change.** `Engine::restore` merges saved archetypes whose signatures become equal when a
  component no longer exists. When any merge happens, ids cannot be kept: the restore then uses the version 1 rule
  above. Without a merge, ids, marks and the counter come back as saved. The bit-equal promise is for the same build,
  where no merge happens.
- **The inspector has no C API or TS client today** **[fact]** (`plugins/inspector/native/include/oly/inspector/plugin.hpp`
  says "Native only"). The stale-page rule (design §5.6) applies to `Plugin::page` and to its one caller,
  `plugins/inspector_imgui`.
- **S8w's shape.** A pool of 64 tags, a window of 8 tags, moving by 1 tag per wave, probability 0.5 per tag, 2000
  enemies per wave, 60 steps per wave, 3000 steps (50 waves), seed 8. The tags are a C++ template outside the schema
  (`template <uint32_t Index> struct Mutation {}`): a type outside the `.oly` registers on its first `componentId<T>()`
  with no stable id **[fact]** (`engine/runtime/ecs/include/oly/ecs/component.hpp:33-51`), so the `.oly` does not need 64
  declarations. S8w is therefore never saved. Wave `w` (0-based, `WaveClock::wavesCompleted` at the spawn) draws from
  `Mutation<w>` to `Mutation<w + 7>`; every combination holding `Mutation<w + 7>` is new, about 128 new archetypes per wave
  **[inference]**, about 6 400 after 50 waves without removal.

## Global Constraints

- Every loop over `World::archetypes_` skips empty slots (`nullptr`): `refreshObservedFlags`, every `check*`, `image`,
  `stats`, and `Query::initialize`/`QueryById::initialize` when `with` is empty. A missed one is a crash after the first
  removal.
- The archetype with id 0 (the empty signature, `root()`, R-AR-3) is never marked, never in the idle list, never removed.
- `collectArchetypes` during an iteration or during a flush (`iterationDepth() != 0` or `!applying_.empty()`) is a contract
  error (`OLY_ASSERT`, message with the operation and the depth).
- `collectArchetypes(0)` advances the counter and removes nothing.
- Default K is 60 (`EngineConfig::archetypeIdleCollections`, `olyEngineCreate`, TS `EngineConfig`). 0 never removes.
- `Engine::runFixedStep` collects as its last act, after `dispatchEvents` and `applyStateTransition`, on paused steps too.
- I-16, checked by `checkInvariants`: no `bySignature_` value, `componentIndex_` key, cached edge target, `edgeSources`
  entry, `jumpEdges_` key or query matched entry names an archetype that is not live; every empty slot of `archetypes_` is
  in the free id list exactly once and the list holds nothing else; every live archetype with an empty table, except id 0,
  is in the idle list with `emptySince <= collections_`; the idle list holds no archetype twice and no removed one; every
  query's matched list is in strictly ascending id.
- Each change to `table`, `archetype`, `query*`, `command_buffer` or `world` keeps `checkInvariants` covering it and runs
  the `spec-conformance-reviewer` and `perf-reviewer` agents before its commit (`CLAUDE.md`).
- New tests go through the `add-test-case` skill.
- Public API changes update `docs/` and `CHANGELOG.md` `## Unreleased` in the same commit
  (`docs/reference/contributor/docs-style.md`).
- S8 stays frozen (roadmap rule 7): `games/enxame/native/workloads/s8_waves.hpp` and S8's systems do not change.
- Code style: `docs/reference/contributor/code-style.md`; formatting by `./spur format <files>`. Blank lines separate
  steps, not statements; comments only for a reason, a measurement with its date, or a non-local contract.

## Review Focus

1. **An observer registered or removed after a removal.** `refreshObservedFlags` walks `archetypes_`; it must skip the
   freed slot and the flags must still be right. Test in Task 2.
2. **A query created after a removal, with no `with` component** (`queryById` with only `without`, or a `Query<>` with
   `Without<...>`). `initialize` walks every slot; it must match live archetypes only and stay sorted. Test in Task 3.
3. **An archetype reached through an implication edge.** With `imply<A, B>()`, adding `A` jumps to `{A, B}`, which has
   no remove edge back to the source. Removing either side must clear the edge, or a later add follows a dangling
   pointer. Test in Task 2.
4. **A restore across a schema change that merges archetypes.** The save loads, ids fall back to listed order, the
   `World` keeps I-16. Test in Task 5.
5. **A `RowBlock` from `collectBlocks` before a collection.** Its `table` index names a position in the matched list,
   which a removal shifts. A collection is a structural change; the docs say blocks are valid until the next structural
   change, and `collectBlocks` after the collection gives correct blocks. Test in Task 3.

---

### Task 1: S8w, the scenario that grows, and its baseline

The baseline of S8w is this commit: it changes no engine file (design §5.1).

**Files:**
- Create: `games/enxame/native/workloads/s8w_waves.hpp`
- Create: `games/enxame/native/mutations.hpp` (the `Mutation<Index>` tag and the id table)
- Modify: `games/enxame/native/scenario.hpp` (`ScenarioId::S8w` after `S8`)
- Modify: `games/enxame/native/scenario.cpp` (table row, `Listed`, configure and create cases)
- Modify: `games/enxame/native/waves.cpp`, `games/enxame/native/systems.hpp` (`spawnMutatingWave`)
- Modify: `games/enxame/native/headless.cpp:237`, `:520` (S8w records waves like S8)
- Modify: `games/enxame/native/world_hash.cpp` (folds the 64 mutation tags)
- Modify: `games/enxame/cmake/game.cmake` (`enxame.run.S8w`, `enxame.hash.S8w`)
- Modify: `docs/reference/benchmarks/enxame/README.md` (phase 4 section: S8w and its baseline)
- Create: `docs/reference/benchmarks/enxame/<commit7>-S8w-2000.json` (the baseline record)

**Interfaces:**
- Produces: `ScenarioId::S8w`; `enxame::workloads::S8wSeed`, `S8wSizes`, `S8wRun`, `S8wWaves`, `MutationPoolSize = 64`,
  `MutationWindow = 8`; `template <uint32_t Index> struct enxame::Mutation {}`;
  `const std::array<oly::ecs::ComponentId, workloads::MutationPoolSize>& enxame::mutationIds()`;
  `void enxame::spawnMutatingWave(...)` with `spawnWave`'s parameters.

- [ ] **Step 1: Write the workload.** `s8w_waves.hpp`, beside `s8_waves.hpp`, with the values of *S8w's shape* above:
  `S8wSeed = 8`, `S8wSizes{2000}`, `S8wRun{0, 3000}`, `S8wWaves{60, 0.5f, 1024.0f}`, `MutationPoolSize = 64`,
  `MutationWindow = 8`, and
  `static_assert(S8wRun.steps / S8wWaves.stepsPerWave + MutationWindow - 1 <= MutationPoolSize, "S8w: the window must not wrap")`.
  Its comment says why the window moves: every wave makes combinations no earlier wave made, so without removal the
  archetypes grow every wave (row 14).

- [ ] **Step 2: Write `mutations.hpp`.** `Mutation<Index>` is an empty struct; `mutationIds()` builds the 64 ids once
  through `std::make_index_sequence<MutationPoolSize>` and `oly::ecs::componentId<Mutation<Is>>()...` in a function-local
  static. A comment says the tags are outside the schema on purpose, so S8w cannot be saved.

- [ ] **Step 3: Write `spawnMutatingWave`** in `waves.cpp`: as `spawnWave`, but each enemy gets, for each tag of the
  window `[wavesCompleted, wavesCompleted + MutationWindow)`, `commands.addById(enemy, mutationIds()[tag], nullptr)` when
  `chance(random->state, probability)`. Same draw order as `spawnWave`: position x, position y, then the window's tags in
  ascending index.

- [ ] **Step 4: Wire the scenario.** `scenario.cpp`: the row `{"S8w", workloads::S8wSizes, workloads::S8wSeed,
  workloads::S8wRun, ""}`, `Listed` gains `S8w` after `S8`, `configureScenario` registers `spawnMutatingWave` in place of
  `spawnWave` with `S8wWaves` (share the rest of `configureWaves` through a parameter), `createWorld` seeds
  `game::Random{S8wSeed}`. `headless.cpp`: S8w records `measures.waves` exactly like S8. `world_hash.cpp`: after the
  existing tags, fold the presence byte of each `mutationIds()[i]` through `world.hasById`, i ascending.

- [ ] **Step 5: Add the tests.** Through the `add-test-case` skill, in `game.cmake`: `enxame_check_run(S8w S8w on
  --headless --scenario S8w --size 2000 --steps 120 --commit test)` and `enxame_check_hash(S8w S8w <value> ...)` with the
  value the first run prints, then `--threads 8` gives the same value.

- [ ] **Step 6: Run them.** `./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'`.
  Expected: all pass, `enxame.waves.S8_*` and `enxame.hash.*` unchanged (S8's tags, ids and draws did not move).

- [ ] **Step 7: Commit.**

```bash
git add games/enxame docs/reference/benchmarks/enxame/README.md
git commit -m "feat(enxame): add S8w, waves whose modifier combinations are always new"
```

- [ ] **Step 8: Record the baseline.** `sh games/enxame/compare/compare.sh --single <this commit> S8w` (release build,
  frozen run length). Copy the per-wave record to `docs/reference/benchmarks/enxame/<commit7>-S8w-2000.json`. Check:
  archetypes and column bytes grow from wave 1 to wave 50 and the maximum of waves 26–50 is above the maximum of waves
  1–25 for both. If not, widen S8w (more enemies or a larger window) and redo the task before going on: without growth
  S8w does not prove row 14 (design §5.2). Write the numbers in the phase 4 section of the benchmark page and commit
  (`docs(benchmarks): record the S8w baseline before archetype removal`).

---

### Task 2: the `World` removes idle archetypes

Ids are not reused yet: a removed slot stays empty and `archetypes_` still grows. Task 3 adds reuse and the sorted
order.

**Files:**
- Modify: `engine/runtime/ecs/include/oly/ecs/detail/archetype.hpp` (`Archetype` fields)
- Modify: `engine/runtime/ecs/include/oly/ecs/detail/query_cache.hpp` (`onArchetypeRemoved`)
- Modify: `engine/runtime/ecs/include/oly/ecs/query.hpp`, `query_by_id.hpp` (`onArchetypeRemoved`, `initialize` skips
  empty slots)
- Modify: `engine/runtime/ecs/include/oly/ecs/world.hpp`, `engine/runtime/ecs/src/world.cpp`
- Modify: `engine/runtime/ecs/include/oly/ecs/diagnostics.hpp`, `engine/runtime/ecs/src/diagnostics.cpp`
- Test: `engine/runtime/ecs/tests/archetype_removal.cpp` (new suite), `engine/runtime/ecs/tests/contract_death.cpp`
- Docs: `docs/explanation/architecture/ecs.md`, `docs/explanation/architecture/decisions.md`,
  `docs/explanation/architecture/build-and-tests.md` (I-1 to I-16), `docs/explanation/cost-model.md:32`,
  `CHANGELOG.md`

**Interfaces:**
- Produces:

```cpp
// detail/archetype.hpp, in Archetype after removeEdges:
std::vector<Archetype*> edgeSources; // archetypes with a cached add or remove edge into this one, each once
uint64_t emptySince = 0; // the collection count when the table last became empty
bool idle = false; // in World::idle_

// detail/query_cache.hpp, in QueryCacheBase:
virtual void onArchetypeRemoved(const Archetype& archetype) = 0;

// world.hpp, public:
// Removes every archetype, except the empty one, whose table has stayed empty for at least `idleCollections` calls, 0
// never removes. Invalidates every pointer, span and RowBlock into the World; a contract error during an iteration or a
// flush. Engine::runFixedStep calls it once per step.
void collectArchetypes(uint32_t idleCollections);

// diagnostics.hpp:
uint64_t archetypeRemovalCount(const World& world);
// WorldStats: uint64_t archetypeRemovals;
```

- [ ] **Step 1: Write the failing tests** in the new suite `archetype_removal.cpp` (through `add-test-case`). Each test
  ends with `CHECK(checkInvariants(world, &why))`, and so does every collection inside them. With tags `A`, `B`, `C` and a
  data component `Value`:
  - `an archetype empty for K collections is removed`: spawn `e` with `A`, destroy it; `collectArchetypes(3)` twice →
    `archetypeCount(world) == 2`; a third time → `1`, `archetypeRemovalCount(world) == 1`.
  - `an archetype that refills before K is kept`: spawn with `A`, destroy, collect twice, spawn with `A` again, collect
    five times → still 2 archetypes, 0 removals.
  - `the empty archetype is never removed`: `spawn()` then `destroy`, collect 10 times with K = 1 → count 1.
  - `K = 0 never removes`: same as the first test with `collectArchetypes(0)` 10 times → count 2.
  - `an archetype created by an edge and never filled is removed`: `add<A>` then `remove<A>` on one entity; the `{A}`
    archetype is removed after K collections, and `add<A>` on the same entity afterwards works.
  - `edges into a removed archetype are cleared`: `e` in `{A}`; `add<B>(e)` (caches `{A}`→`{A, B}`), `remove<B>(e)`
    (caches `{A, B}`→`{A}`, `{A, B}` now empty); collect with K = 1 → `{A, B}` removed; `add<B>(e)` creates `{A, B}`
    again and `has<B>(e)`; `checkInvariants` after each step.
  - `implication edges are cleared both ways` (Review Focus 3): `imply<A, Value>()`; `e` in `{}`; `add<A>(e)` lands in
    `{A, Value}`; destroy `e`; collect with K = 1 → `{A, Value}` removed; spawn `f`, `add<A>(f)` → `has<Value>(f)`.
  - `jump edges are cleared`: a flush that adds `A` and `B` to an entity of `{C}` in one transition (jump edge
    `{C}`→`{A, B, C}`); empty and remove `{A, B, C}`; flush the same commands on another entity of `{C}` → correct.
  - `a query drops a removed archetype`: `Query<const Value>` and `queryById` over `Value` created before; spawn
    `{Value, A}`, destroy, remove → `matchedCount()` decreases by 1 for both; `each` visits only live tables.
  - `observer flags after a removal` (Review Focus 1): remove an archetype, then `onAdd<A>(...)` and `removeObserver` →
    no crash, `checkInvariants` (I-10) passes, the observer runs on the next `add<A>`.
  - `stats skip removed archetypes`: after a removal, `stats(world).archetypes.size() == archetypeCount(world)` and every
    `ArchetypeStats::id` names a live archetype; `stats(world).archetypeRemovals == 1`.

  In `contract_death.cpp` (through `add-test-case`): `collectArchetypes` inside `query.each(...)` dies with the message
  containing `collectArchetypes`; `collectArchetypes` inside an `onAdd` observer during `flush` dies.

- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^ecs\.'`. Expected: build errors on `collectArchetypes`
  and `archetypeRemovalCount`.

- [ ] **Step 3: Implement.**
  - `World` gains `std::vector<detail::Archetype*> idle_`, `uint64_t collections_ = 0`, `uint64_t archetypeRemovals_ = 0`.
  - `noteEmptied(detail::Archetype&)`, `[[gnu::noinline]]`, private: returns for id 0; sets `emptySince = collections_`;
    pushes to `idle_` when not `idle`. Called by `findOrCreate` for a new archetype, and after `fillHole` in
    `destroyNotifying` and `moveEntity` when the source table's `count()` is 0.
  - Where a cached edge is stored (`edgeFor`), push the source into the target's `edgeSources` if absent (cold).
  - `collectArchetypes`: asserts (Global Constraints); `++collections_`; returns for K = 0; walks `idle_`: a non-empty
    archetype leaves the list (`idle = false`), an empty one with `collections_ - emptySince >= idleCollections` is
    removed, the rest stay. Compacts `idle_` in place.
  - `removeArchetype(detail::Archetype&)`, private: erases `bySignature_`; erases its id from `componentIndex_[c]` for each
    `c` of its signature; for each source in `edgeSources`, erases from the source's `addEdges` and `removeEdges` every
    entry whose `target` is it; for each target of its own edges, erases it from the target's `edgeSources`; erases every
    `jumpEdges_` entry whose key has its id as source or destination; calls `onArchetypeRemoved` on every query of
    `queries_`; resets `archetypes_[id]`; `++archetypeRemovals_`. `SmallMap` gains `erase(key)` if it lacks one
    (`engine/runtime/core/include/oly/core/small_map.hpp`, with a unit test in core's suite).
  - `Query`/`QueryById::onArchetypeRemoved`: erase the matched entry whose `archetype` is it, if any.
  - Every loop over `archetypes_` skips `nullptr` (Global Constraints). `archetypeCount` counts live slots; `stats`
    lists live archetypes in id order.
  - `checkInvariants` gains `checkRemoval` for I-16 (the free-list clause comes in Task 3); `checkArchetypes` compares
    `bySignature_.size()` with the number of live slots.

- [ ] **Step 4: Run the tests.** `./spur test -R '^(ecs|core)\.'`, then `./spur test` and `./spur tsan-test`. Expected:
  all pass, the existing `ecs` suites and the fuzz included.

- [ ] **Step 5: Review.** Run the `spec-conformance-reviewer` and `perf-reviewer` agents on the diff. The perf review
  checks the compare after `fillHole` in `moveEntity` and `destroyNotifying` in the release assembly, and that
  `pushUninitialized` did not change. Fix what they find.

- [ ] **Step 6: Docs.** `ecs.md`: drop "Archetypes are never removed, so pointers are stable"; say an `Archetype*` is
  stable until a collection removes it, and describe the idle list. `decisions.md`: replace the row "Archetypes never
  removed" with "Archetypes removed after K idle collections | bounded archetypes and column memory for games that keep
  making new combinations | a pass over the idle list per step; query caches and edges updated on removal; an
  `Archetype*` is stable only until a collection". `build-and-tests.md`: I-1 and I-3 to I-16. `cost-model.md:32`: the
  sentence about archetypes never removed becomes the K rule. `CHANGELOG.md` `## Unreleased`: `World::collectArchetypes`,
  `archetypeRemovalCount`, `WorldStats::archetypeRemovals`, and the breaking note "an `Archetype*` or a `RowBlock` held
  across a collection is invalid".

- [ ] **Step 7: Commit.**

```bash
git add engine/runtime docs CHANGELOG.md
git commit -m "feat(ecs): remove archetypes that stay empty for K collections"
```

---

### Task 3: reused ids and the sorted visit order

**Files:**
- Modify: `engine/runtime/ecs/include/oly/ecs/world.hpp`, `engine/runtime/ecs/src/world.cpp` (`freeIds_`,
  `findOrCreate`)
- Modify: `engine/runtime/ecs/include/oly/ecs/query.hpp`, `query_by_id.hpp` (`onArchetypeCreated` inserts in place)
- Test: `engine/runtime/ecs/tests/archetype_removal.cpp`
- Docs: `docs/explanation/architecture/ecs.md`, `docs/reference/contract/parallel.md` (block order),
  `docs/reference/cpp/` page of `Query` if it states an order, `CHANGELOG.md`

**Interfaces:**
- Consumes: Task 2's `collectArchetypes`, `removeArchetype`, `onArchetypeRemoved`.
- Produces: `std::vector<detail::ArchetypeId> freeIds_` in `World`, kept in descending order so `back()` is the lowest
  free id. `findOrCreate` takes `freeIds_.back()` when not empty, else appends.

- [ ] **Step 1: Write the failing tests** in `archetype_removal.cpp`:
  - `a removed id is reused lowest first`: create `{A}` (id 1), `{B}` (id 2), `{C}` (id 3); remove `{B}` then `{A}` in
    one collection; create `{C, A}` → id 1; create `{C, B}` → id 2; then `{A, B}` → id 4. Ids read through
    `stats(world).archetypes[i].id` with their signatures.
  - `archetypes_ does not grow with combinations ever seen`: 100 rounds of spawn with a new tag combination, destroy,
    collect with K = 1 → `stats(world)` never lists an id above 2.
  - `queries created before and after visit tables in ascending id` (typed, by id, `collectBlocks`): build the reuse
    above so a recreated archetype gets id 1 while ids 3 and 4 hold rows; a `Query<const Value>` created at the start
    and one created at the end (different filter to get a distinct cache entry, e.g. `With<Value>`), and the same with
    `queryById`, visit the entities in the same order, ascending archetype id; `collectBlocks` gives blocks in the same
    table order.
  - `a query with no with component after a removal` (Review Focus 2): `queryById` with only `without = {A}` created
    after a removal matches exactly the live archetypes without `A`, in ascending id.
  - `collectBlocks after a collection` (Review Focus 5): `collectBlocks`, collect (removes a table before the others), then
    `collectBlocks` again → blocks cover each live row exactly once and `eachIn` over them sees the right entities.

- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^ecs\.'`. Expected: the id and order tests fail (ids
  keep growing, appended entries out of order).

- [ ] **Step 3: Implement.** `removeArchetype` inserts the id into `freeIds_` keeping it descending; `findOrCreate`
  reuses `freeIds_.back()`; `onArchetypeCreated` inserts at `std::lower_bound` by `archetype->id` instead of
  `push_back`. I-16 gains the free-list clause and the ascending-order clause (Global Constraints).

- [ ] **Step 4: Run the tests.** `./spur test`, `./spur tsan-test`. Expected: all pass.

- [ ] **Step 5: Review.** `spec-conformance-reviewer` and `perf-reviewer` on the diff (the insertion is cold; the
  iteration loops must not change).

- [ ] **Step 6: Docs.** `ecs.md` and `parallel.md`: a query visits tables in ascending archetype id, and ids are
  reused, so the order is a function of the `World`'s state, not of when the query was created. `CHANGELOG.md`.

- [ ] **Step 7: Commit.**

```bash
git add engine/runtime docs CHANGELOG.md
git commit -m "feat(ecs): reuse removed archetype ids and keep query tables in id order"
```

---

### Task 4: the image carries ids, the counter and the marks

**Files:**
- Modify: `engine/runtime/ecs/include/oly/ecs/snapshot.hpp`, `engine/runtime/ecs/src/snapshot.cpp`
- Modify: `engine/runtime/ecs/include/oly/ecs/world.hpp` (`image`/`restore` comments), `engine/runtime/ecs/src/world.cpp`
  (a `createAt(id, signature)` helper shared with `findOrCreate`)
- Modify: `engine/runtime/ecs/bench/snapshot.cpp` if it builds a `WorldImage` by hand
- Test: `engine/runtime/ecs/tests/snapshot.cpp`, `engine/runtime/ecs/tests/contract_death.cpp`
- Docs: `docs/explanation/architecture/ecs.md:76`, `CHANGELOG.md`

**Interfaces:**
- Consumes: Tasks 2–3 (`collections_`, `emptySince`, `freeIds_`, `idle_`).
- Produces:

```cpp
struct ArchetypeImage {
  uint32_t id;
  uint64_t emptySince; // the collection count when the table last became empty; read only when entities is empty
  std::vector<ComponentId> signature; // sorted, tags included
  std::span<const Entity> entities; // row order
  std::vector<ColumnImage> columns; // the data components of the signature, in ComponentId order
};

struct WorldImage {
  std::vector<uint32_t> generations;
  std::span<const uint32_t> freeList;
  uint32_t archetypeSlots; // ids below it that no archetype holds are free, reused lowest first
  uint64_t collections; // calls to World::collectArchetypes so far
  std::vector<ArchetypeImage> archetypes; // ascending id; [0] is the empty archetype, id 0
};
```

- [ ] **Step 1: Write the failing tests** in `snapshot.cpp`:
  - `an image lists live archetypes in ascending id with their marks`: after a removal and a reuse, `image().archetypes`
    ids are ascending, skip the free id, `archetypeSlots` equals the slot count, `collections` equals the calls made, and
    an empty archetype's `emptySince` is the count when it emptied.
  - `a restored World removes and reuses like the original`: original with a free id and an empty, not yet removed
    archetype; `restore` into a new `World`; then apply the same operations to both (collect with K so the empty one is
    removed, create two new signatures) → `stats` of both list the same ids and signatures, and a `Query` created before
    the restore in the target visits the same entity order as one in the original.
  In `contract_death.cpp`: `restore` of an image with two archetypes of the same id, with an id at or above
  `archetypeSlots`, or whose `[0]` is not id 0, dies.

- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^ecs\.'`. Expected: build errors on the new fields.

- [ ] **Step 3: Implement.** `image()` fills the new fields from live slots. `validateImage` checks the new rules.
  `restore` resizes `archetypes_` to `archetypeSlots`, creates each image archetype at its id through `createAt` (root
  stays at 0), rebuilds `freeIds_` from the empty slots, sets `collections_`, sets each empty archetype's `emptySince`
  from the image and rebuilds `idle_` in ascending id. The assert that only the root exists stays (design §5.5).

- [ ] **Step 4: Run the tests.** `./spur test`. Expected: all pass, the `app` save tests included (they still write
  version 1 bytes; Task 5 changes the format).

- [ ] **Step 5: Review.** `spec-conformance-reviewer` on the diff.

- [ ] **Step 6: Docs and commit.** `ecs.md:76` and `snapshot.hpp`: "ascending id" in place of "creation order", the
  sentence about phase 4 adding to the image becomes what it now holds. `CHANGELOG.md`: the new `WorldImage` fields.

```bash
git add engine/runtime docs CHANGELOG.md
git commit -m "feat(ecs): save archetype ids, the collection count and the empty marks in the image"
```

---

### Task 5: save format version 2

**Files:**
- Modify: `engine/runtime/app/include/oly/app/detail/save_format.hpp` (`SaveVersion = 2`, the header comment)
- Modify: `engine/runtime/app/src/save.cpp:215-236`, `engine/runtime/app/src/save_reader.cpp` (reads 1 and 2),
  the `SavedArchetype` struct, `engine/runtime/app/src/restore.cpp` (`buildImage`)
- Test: `engine/testing/fixture/plugins/saves/saves_test.cpp`, the save reader tests (`engine/runtime/app/tests/` or
  `engine/testing/fixture/plugins/saves/reader/`, wherever version refusal is tested today)
- Docs: `docs/reference/contract/save-and-restore.md` (lines 9, 15, 84), `docs/explanation/save-and-reflection.md:21`,
  `docs/explanation/architecture/decisions.md:54`, `CHANGELOG.md`

**Interfaces:**
- Consumes: Task 4's `WorldImage` fields.
- Produces: archetypes section of version 2: `u64 collections`, `u32 slot count`, `u32 count`, then per archetype `u32 id`,
  `u64 empty since`, followed by what version 1 has. `SavedArchetype` gains `uint32_t id` and `uint64_t emptySince`;
  `SaveReader` gains `uint64_t collections()` and `uint32_t archetypeSlots()`.

- [ ] **Step 1: Write the failing tests.**
  - In `saves_test.cpp`, `a restored world continues like the original across a removal and an id reuse`: a `Rig` whose
    `Engine` has `archetypeIdleCollections = 3`; a system (fixture only) that, on given steps, gives an entity a tag
    combination and later takes it away, so that at the save step one archetype is empty and not yet removed and one id
    is free; save; restore into a second `Rig`; run both 20 more frames, during which the empty one is removed and a new
    combination reuses an id. Then `checkSameEntities`, equal `stats` ids and signatures, and a `Query` over the fixture's
    component visits the same entity sequence in both (design §5.5).
  - `a version 1 save still restores`: write version 1 bytes (the fixture builds them with `ByteWriter`, or a checked-in
    file if the reader tests already use one), restore → loads, ids in listed order, `checkInvariants` passes.
  - `a schema change that merges archetypes restores` (Review Focus 4): use the existing dropped-component fixture
    (the test where a saved component no longer exists) with two saved archetypes that become one → loads,
    `checkInvariants` passes.
  - The existing "format version is not 1" refusal test becomes "is not 1 or 2" (version 3 refused).

- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^(app|saves)'` (the fixture's test prefix as `ctest -N`
  lists it). Expected: the continuation test fails (the restored ids differ), the v1 test fails only if the writer change
  is done first.

- [ ] **Step 3: Implement.** Writer: version 2 fields from the image. Reader: branch on version for the archetypes
  section; version 1 fills `id` with the index, `emptySince` 0, `collections` 0, `archetypeSlots` with the count.
  `buildImage`: when every merged archetype has exactly one source, copy `id` and `emptySince` from it and `collections`
  and `archetypeSlots` from the reader, and order `plan.image.archetypes` by id; otherwise listed order, slots = merged
  count, 0 and 0. The header comment of `save_format.hpp` describes version 2 and says that version 1 still reads.

- [ ] **Step 4: Run the tests.** `./spur test`, then the Enxame save tests:
  `./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'`. Expected: all pass.

- [ ] **Step 5: Docs and commit.** The contract page: format version 2, archetypes in ascending id with their ids, the
  collection count and the empty marks; version 1 still restores. `save-and-reflection.md:21` and `decisions.md:54`:
  "ascending id" for "creation order". `CHANGELOG.md`: format version 2.

```bash
git add engine docs CHANGELOG.md
git commit -m "feat(app): save format version 2 keeps archetype ids, so a restore removes like the original"
```

---

### Task 6: the engine collects once per fixed step

**Files:**
- Modify: `engine/runtime/app/include/oly/app/engine.hpp:44-51`, `engine/runtime/app/src/engine.cpp:452-473`
- Modify: `engine/runtime/capi/include/oly/capi/engine_api.h:53-56`, `engine/runtime/capi/src/engine_api.cpp:162-163`,
  `engine/runtime/capi/tests/foreign_client.c:113`, every other `olyEngineCreate` caller (`grep -rn olyEngineCreate`)
- Modify: `engine/environments/web/clients/typescript/core/src/engine.ts` (`EngineConfig`), `module.ts:55`,
  `bridge.ts:255-256`, `runtime.ts:360`
- Test: `engine/runtime/app/tests/archetype_collection.cpp` (new suite), `engine/runtime/capi/tests/engine_api.cpp`
- Docs: `docs/reference/c-api.md`, `docs/reference/typescript/` (engine config page), `docs/explanation/architecture/app.md`,
  `docs/reference/contract/loop.md` (what a fixed step does last), `CHANGELOG.md`

**Interfaces:**
- Consumes: `World::collectArchetypes(uint32_t)`, `archetypeCount`, `archetypeRemovalCount`.
- Produces: `EngineConfig::archetypeIdleCollections` (`uint32_t`, default 60, after `threadCount`);
  `OlyEngine* olyEngineCreate(double fixedHz, uint32_t maxStepsPerFrame, uint32_t maxEventRounds, uint32_t threadCount, uint32_t archetypeIdleCollections)`;
  TS `EngineConfig.archetypeIdleCollections?: number` (default 60).

- [ ] **Step 1: Write the failing tests** in `archetype_collection.cpp`, an `Engine` with `fixedHz = 60` and
  `archetypeIdleCollections = 3`, a system that destroys a tagged entity on step 0:
  - `the engine removes an archetype after K fixed steps`: after frames covering steps 0–2, the archetype is still there;
    after step 3 → removed (`archetypeRemovalCount == 1`).
  - `paused steps collect too`: pause after step 0 → the archetype is still removed after 3 more fixed steps.
  - `an event handler that empties a table counts from that step`: the destroy happens in a handler, same result.
  - `0 never removes`: `archetypeIdleCollections = 0`, 100 steps → 0 removals.
  In `engine_api.cpp`: `olyEngineCreate(60.0, 5, 16, 1, 1)`, an entity whose archetype empties, two fixed steps →
  removed (reach the `World` the way the other C API tests do).

- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^(app|capi)\.'`. Expected: build errors on the field and
  on the fifth argument.

- [ ] **Step 3: Implement.** `runFixedStep` ends with `world_.collectArchetypes(config_.archetypeIdleCollections)` after
  the clock line, with a comment that it also runs on paused steps so that the collection count does not depend on the
  pause. The C API passes the argument through; the TS bridge passes `config.archetypeIdleCollections ?? 60`.

- [ ] **Step 4: Run the tests.** `./spur test`, `./spur games-test`, `./spur native-games-test`, `./spur windows-test`,
  `./spur consumer-test`. Expected: all pass.

- [ ] **Step 5: Docs and commit.** `loop.md`: the fixed step's last act is a collection. `c-api.md`, the TS reference
  and `app.md`: the new parameter and field. `CHANGELOG.md`: breaking C API change (`olyEngineCreate` gains an argument)
  and the new field.

```bash
git add engine docs CHANGELOG.md
git commit -m "feat(app): collect idle archetypes at the end of every fixed step"
```

---

### Task 7: the inspector pages by id and detects a stale list

**Files:**
- Modify: `plugins/inspector/native/include/oly/inspector/plugin.hpp:25-58`, `plugins/inspector/native/src/plugin.cpp:112-150`
- Modify: `plugins/inspector_imgui/native/src/frontend.cpp:190-205`
- Test: `plugins/inspector/native/tests/fields.cpp:320-335`, `plugins/inspector_imgui/native/tests/overlay.cpp` if it pages
- Docs: the inspector reference page under `docs/reference/plugins/`, `CHANGELOG.md`

**Interfaces:**
- Produces:

```cpp
struct ArchetypeSummary {
  uint32_t id;
  std::vector<std::string_view> components;
  uint32_t rowCount;
};

struct Page {
  std::vector<ecs::Entity> entities;
  bool stale; // the archetype was removed or its id reused since list(): list again
};

// Up to `count` entities of the archetype `archetype` names, from row `first`. Takes one World::image().
Page page(const ArchetypeSummary& archetype, uint32_t first, uint32_t count) const;
```

- [ ] **Step 1: Write the failing tests** in `fields.cpp`: the existing paging test uses the new signature; new
  `a page after a removal is stale`: `list()`, empty the listed archetype and run the engine past K steps, `page(summary,
  0, 10)` → `stale` and no entities; `a page after an id reuse is stale`: same, then create a different signature that
  takes the id → `stale`, never the new archetype's entities.

- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^inspector'`. Expected: build errors.

- [ ] **Step 3: Implement.** `list()` fills `id`. `page` finds the image archetype with that id and compares its
  component names with `archetype.components`; absent or different → `{{}, true}`. The imgui frontend re-lists when a
  page is stale.

- [ ] **Step 4: Run the tests.** `./spur test`, `./spur native-games-test`. Expected: all pass.

- [ ] **Step 5: Docs and commit.**

```bash
git add plugins docs CHANGELOG.md
git commit -m "feat(inspector): page an archetype by id and report a stale listing"
```

---

### Task 8: the harness measures removal

**Files:**
- Modify: `games/enxame/native/command_line.cpp`, `command_line.hpp` (`--archetype-idle <n>`)
- Modify: `games/enxame/native/headless.cpp` (passes it to `EngineConfig`; per-wave `archetypeRemovals`; S3's
  `archetypeRemovals`)
- Create: `games/enxame/tests/check_wave_growth.cmake`
- Modify: `games/enxame/cmake/game.cmake` (S8w growth tests; S8 and hash expectations if they moved)
- Modify: `games/enxame/compare/summarize.py`, `test_summarize.py` only if they reject the new fields

**Interfaces:**
- Consumes: `EngineConfig::archetypeIdleCollections`, `WorldStats::archetypeRemovals`.
- Produces: `measures.waves[i].archetypeRemovals` (S8, S8w); S3 `measures.archetypeRemovals { "total": n,
  "afterSettling": n }`, where settling is the first `2 × K` steps (or every step when K = 0).

- [ ] **Step 1: Write the failing tests** in `game.cmake`, through `add-test-case`:
  - `enxame.waves.S8w_bounded`: `--headless --scenario S8w --size 2000 --steps 1200 --commit test` (20 waves, default
    K); `check_wave_growth.cmake -DEXPECT=bounded` checks that the maximum of waves 11–20 is at most the maximum of waves
    1–10, for `archetypes` and for `columnBytes`.
  - `enxame.waves.S8w_growing`: the same with `--archetype-idle 0` and `-DEXPECT=growing` (the maximum of the later half
    is above the earlier half, for both).
  - `enxame.usage.archetype_idle`: `--archetype-idle x` is refused with `--archetype-idle must be a number`.

- [ ] **Step 2: Run them and see them fail.** The Enxame test command of Task 1. Expected: the new tests fail (unknown
  flag).

- [ ] **Step 3: Implement** the flag (default: leave `EngineConfig`'s 60), the records and the cmake check.

- [ ] **Step 4: Run the Enxame tests.** Expected: the new tests pass. Then read what moved:
  - `enxame.waves.S8_threads1/8` expect 257 archetypes at the last wave of 120 steps. With K = 60 the S8 archetypes empty
    at the wave's last step and refill on the next, so they should stay **[inference]**. If the count changes, the new
    value goes into `game.cmake` with the reason in its comment.
  - `enxame.hash.*`: a reused id can reorder tables and so random draws (design §5.4). If a value changes, check that
    the `threads1` and `threads8` values are equal, take the new value, and run `sh games/enxame/web/s5.sh`: the web hash
    must equal native. Record the old and new values with this reason for the benchmark page (Task 9).

- [ ] **Step 5: Commit.**

```bash
git add games/enxame
git commit -m "feat(enxame): measure archetype removal per wave and per step"
```

---

### Task 9: the gate, the measurements and the roadmap change

**Files:**
- Modify: `docs/reference/benchmarks/enxame/README.md` (phase 4 section)
- Create: the records under `docs/reference/benchmarks/enxame/` (S8w at default K and K = 0, the compare against phase 0)
- Modify: `docs/reference/limits.md:11`
- Modify: `docs/superpowers/README.md` only if it lists plans or phase status

- [ ] **Step 1: Row 14.** S8w over 50 waves (`--steps 3000`), release build, twice: with the default K and with
  `--archetype-idle 0`. `compare.sh` passes no extra flag, so run the release harness binary directly
  (`--headless --scenario S8w --size 2000 --steps 3000 --commit <head7> --out <file>`), once per setting. Gate: with removal on, max of waves 26–50 ≤ max of waves 1–25 for archetypes and column
  bytes; with it off, the later maximum is above the earlier one. Write both curves (every 5th wave and the maxima) and
  the resident bytes of S8 and S8w with and without removal, saying whether removal changes their slope (design §5.2).

- [ ] **Step 2: S3 does not churn.** S3 at the default K: `measures.archetypeRemovals.afterSettling == 0`. Write it.

- [ ] **Step 3: No regression.** `sh games/enxame/compare/compare.sh 5eec212 <head>` with the measurement override
  phase 3 used. Write the p50 ratios of S1 to S8 beside phase 3's. Not gated; a cost visible in S1 or S3 is explained
  in the section (design §5.2).

- [ ] **Step 4: Row 3.** If Task 8 changed a hash, the section gives the old and new value and the reason (reused ids
  reorder tables, so random draws differ from phase 3), and confirms threads 1 = threads 8 = web.

- [ ] **Step 5: Limits.** `limits.md:11`: the row becomes "sparse storage, relations between entities | a later phase";
  removal of empty archetypes leaves the table.

- [ ] **Step 6: Final review.** `./spur test`, `./spur tsan-test`, `./spur games-test`, `./spur native-games-test`,
  `./spur windows-test`, `./spur consumer-test`, the Enxame tests, `./spur format-check`. Run `spec-conformance-reviewer`
  and `perf-reviewer` over the whole branch diff since the design commit (`2ef0a2a..HEAD`).

- [ ] **Step 7: Commit.**

```bash
git add docs
git commit -m "docs(benchmarks): record phase 4, archetype removal bounds S8w"
```
