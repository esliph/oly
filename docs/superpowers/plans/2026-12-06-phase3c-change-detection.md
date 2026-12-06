# Phase 3c — change detection Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A system asks for the rows whose component changed since it last ran, tables with no change are skipped
without visiting their rows, and `propagateTransforms` in `essentials2d` and `essentials3d` recomputes only what changed
(row 11), while S1 stays at most 0.35 of phase 0 at the p50 (row 2).

**Architecture:** Every table column keeps a 64-bit tick per row and its largest tick. Every mutable access in the `ecs`
layer marks: a row entering a table (spawn, move, restore) in every column, an in-place write in its column, a mutable
query over the rows it visits, a mutable `get`. The `World` holds the change tick that a write outside a system takes;
the `Engine` reserves ticks per segment of a phase in dispatch order and keeps each system's last-run tick, which it hands
to `Query` and `Lookup` through the run context. `Changed<T>` is a query filter that skips a table by its column's
largest tick, then a row by its row tick.

**Tech Stack:** C++20, doctest, CMake, Docker through `./spur`; TypeScript for one fixture test.

**Spec:** `docs/superpowers/specs/2026-12-06-phase3c-change-detection-design.md` (called *the design*), with
`docs/superpowers/specs/2026-12-03-phase3-jobs-determinism-design.md` §5.6, §5.8, §5.10 and §6 (called *the phase 3
spec*). Read both before any task.

## Decisions this plan adds to the design

**[author decision]** unless marked otherwise. The names are the builder's (design §6); these are the ones every task
uses.

- **Names.** `oly::ecs::Tick` (`uint64_t`) and `oly::ecs::ChangeTicks { Tick current; Tick lastRun; }` in a new
  `oly/ecs/tick.hpp`; the filter `oly::ecs::Changed<T>` beside `With`/`Without` in `query.hpp`; the `World`'s counter is
  the *change tick* (`World::changeTick()`), and a row's tick is read with `World::changeTickOf<T>(entity)`. The
  glossary gets *change tick*.
- **The counter.** A new `World` starts at change tick 1, and a system that never ran has last-run tick 0, so its first
  run sees every row. `World::advanceChangeTick(count)` returns the first of `count` new ticks and leaves `changeTick()`
  at the last of them.
- **Ticks per segment, not per phase.** Before each segment of a phase (`PhaseSegment`, `engine/runtime/app/src/
  phase_job.hpp`), the `Engine` calls `advanceChangeTick(segment.count)` and gives the system in slot `s` the tick
  `first + (s − segment.firstSlot)`; after the segment it calls `advanceChangeTick(1)`. An alone segment holds one system,
  so during an exclusive system `changeTick()` *is* its tick and its writes through `ecs::World&` carry it; with one
  reservation per phase they would carry a later tick and the system would see its own writes in its next run. Segments
  do not depend on the thread count, so the ticks do not either.
- **A system that did not run** (condition false, paused) keeps its last-run tick, so its next run sees every write
  since it last ran (phase 3 spec §5.6).
- **Marking on entry.** `Table::pushUninitialized` and `Table::appendBlock` take the tick and mark every column of the
  new rows. That covers spawn, `materialize`, every move between tables (design §4.3, third bullet) and `restore` with no
  code at each caller. `fillHole` and `reserve` carry the ticks with the values.
- **Const never marks.** `World::get<const T>`/`tryGet<const T>` and a `const T` query column do not mark; `get<T>`/
  `tryGet<T>` do. `World::tryGetById` gains a `const` overload that does not mark; the non-const one marks. The C API has
  no read-only `olyComponentGet`, so it always marks, and a TS `world.get` marks too: an extra change, never a missed one,
  written in `limits.md`.
- **`Changed<T>`** takes one data component (not a tag), at most one per query (`static_assert`). It matches like
  `With<T>`, so `T` need not be iterated. It is part of the query key. In `app`, it declares a read of `T`, because the
  filter reads `T`'s ticks while a writer of `T` writes them; `With`/`Without` stay undeclared (`limits.md:11`).
- **`Changed<T>` is for row visits.** `each`, `eachIn` and `eachParallel` honor it. `eachBlock`, `eachBlockIn`,
  `eachBlockParallel`, `single` and `trySingle` on a query with `Changed<T>` are a contract error in `ecs` (OLY_ASSERT)
  and do not compile in `app` (`requires`): a span cannot leave a row out, and `single` counts table rows.
- **Ticks reach `ecs::Query` per call.** Each iteration method (`each`, `eachBlock`, `single`, `trySingle`,
  `collectBlocks`, `eachIn`, `eachBlockIn`) gets an overload taking `const ChangeTicks&` first; the existing form forwards
  `{changeTick(), 0}`. The query reads the `World`'s change tick through a pointer held by `QueryCacheBase`, as it already
  holds `iterating_`. A cached query is shared by systems, so it cannot store a last-run tick.
- **Largest tick.** A mutable unfiltered iteration fills the row ticks of the range, one `std::fill_n` per mutable
  column, then raises the column's largest tick, before the callback (design §4.4). `collectBlocks` raises the largest
  tick of every mutable column of every table it keeps, so parallel blocks write only their own row ticks. A single-row
  mark (`get`, `tryGet`, in-place `add`) raises the largest tick through a relaxed `std::atomic_ref<Tick>`, because a
  `Lookup<T>` may write from several blocks of one parallel query; `static_assert(std::atomic_ref<Tick>::is_always_lock_free)`.
- **`World::get<T>(entity, tick)` and `tryGet<T>(entity, tick)`** mark with the given tick: the path of `Lookup<T>`,
  which holds its system's tick. A tick above `changeTick()` is a contract error.
- **New invariant I-15**: every row tick of a column is at most the column's largest tick, which is at most the `World`'s
  change tick. `checkInvariants` checks it; the ECS spec's table gets the row.
- **`propagateTransforms` roots.** The design's §4.3 has each root query take `Changed<T>` on its local component. That
  is wrong for the current bodies: the `Position` pass resets `angle` and the scale to `{0, 1, 1}`, so a root whose
  `Position` changed and whose `Rotation` did not would lose its angle. The plan carries every local change into
  `WorldTransform`'s tick first, then reruns the three bodies of today on `Changed<WorldTransform>`:
  - three *touch* queries, `Query<WorldTransform, Without<Parent>, Changed<Position>>` (and `Rotation`, `Scale`), whose
    callback is empty: visiting a mutable row marks it;
  - the three queries of today with `Changed<WorldTransform>` added, iterated with `each` (`eachBlock` cannot filter).
  A root is recomputed exactly when a local or its `WorldTransform` changed, the same three writes in the same order as
  today, so the result equals a full recompute bit for bit, a foreign write to a root's `WorldTransform` included.
- **`propagateTransforms` children.** A child is recomputed when its `Position`, `Rotation`, `Scale`, `Parent` or
  `WorldTransform` changed, or its parent's `WorldTransform` changed, or its parent has no `WorldTransform` (a parent that
  lost it leaves no tick to read, so such a child is recomputed every run). It reads through a new
  `Lookup<const WorldTransform>` and writes through `Lookup<WorldTransform>::get`, because a read through the mutable
  `Lookup` would mark the parent and recompute the whole tree. `Lookup::changed` asserts on a missing component, so
  `Rotation` and `Scale` are checked with `has` first.
- **The TS proof.** The phase 3 spec §6 asks for "the TS fixture game writes a position through a column view and the
  incremental transform matches". The TS fixture game has no `essentials2d`, and adding a dimension to it is out of
  scope. The plan proves the same path, TS column view → C API → marking, with C++ helpers in the fixture that count the
  rows of `game::Position` changed since a mark.

## Global Constraints

- Toolchain only in Docker, through `./spur`; no C++ compiler on the host (`CLAUDE.md`).
- Ticks are `uint64_t`; nothing wraps and no clamp pass exists (design §4.1, **[user decision]**).
- Ticks are not saved; the save format does not change (phase 3 spec §5.6).
- `Changed<T>` is not reachable from the C API or TS (phase 3 spec §5.8); written in `limits.md`.
- No recorded `enxame.hash.*`, `enxame.save.*`, `enxame.waves.*` or `enxame.replay_determinism` value changes, on 1 and
  on 8 threads (roadmap rule 7). Ticks are never hashed, so a change means a marking bug.
- Row 2: S1 at 100 000 on 8 threads stays at most **0.35** of `5eec212` at the p50 (design §4.5).
- Changes to `table`, `archetype`, `query*`, `command_buffer` or `world` keep `checkInvariants` covering them and go
  through the `spec-conformance-reviewer` and `perf-reviewer` agents before their commit (`CLAUDE.md`).
- Public API changes update `docs/` and `CHANGELOG.md` `## Unreleased` in the same commit
  (`docs/reference/contributor/docs-style.md`).
- New tests through the `add-test-case` skill. Code style: `docs/reference/contributor/code-style.md`;
  `./spur format <files>` formats C++.

## Review Focus

- A system must not see its own writes in its next run, including an exclusive system writing through `ecs::World&`.
  Pinned by `a system does not see its own writes in its next run` and `an exclusive system does not see its own
  writes` (Task 3).
- A system that did not run for some steps must see, in its next run, every write it missed. Pinned by `a system that
  did not run sees the writes of the steps it missed` (Task 3).
- The rows a `Changed<T>` query visits must not depend on the thread count. Pinned by `eachParallel with Changed visits
  the rows each visits, on 1 and 4 threads` (Task 3).
- A read must not mark: an observer or a reader that takes `T*` through a mutable path would make every row look changed
  and silently undo the incrementality. Pinned by `get<const T> and a const query do not mark` (Task 1) and by `moving
  only a root recomputes its subtree and nothing else` (Task 5), which fails if any read on the propagation path marks.
- A row that only moved tables (a tag added) must read as changed in every column it keeps. Pinned by `adding a tag
  marks every column the row keeps` (Task 1).

---

### Task 1: Ticks in tables and in the `World`

**Files:**
- Create: `engine/runtime/ecs/include/oly/ecs/tick.hpp`
- Modify: `engine/runtime/ecs/include/oly/ecs/detail/table.hpp`, `engine/runtime/ecs/src/table.cpp`
- Modify: `engine/runtime/ecs/include/oly/ecs/world.hpp`, `engine/runtime/ecs/src/world.cpp` (`place`, `moveEntity`,
  `addById`, `replaceNotifying`, `materialize`, `transitionTo`, `writeValues`, `checkArchetypes`),
  `engine/runtime/ecs/src/snapshot.cpp:131`
- Modify: `engine/runtime/ecs/include/oly/ecs/detail/test_access.hpp`
- Create: `engine/runtime/ecs/tests/change_detection.cpp`; modify `engine/runtime/ecs/tests/CMakeLists.txt`,
  `engine/runtime/ecs/tests/contract_death.cpp`, `engine/runtime/ecs/tests/invariants.cpp`,
  `engine/runtime/ecs/tests/unit_table.cpp` (new `pushUninitialized` signature)
- Modify: `docs/superpowers/specs/2026-10-16-ecs-archetype-spec.md` (I-15 row after I-14, `:386`),
  `docs/reference/cpp/world-and-entities.md`, `docs/explanation/architecture/ecs.md` (`:81` and the invariant count at
  `:85`), `docs/reference/glossary.md`, `CHANGELOG.md`

**Interfaces:**
- Produces, in `tick.hpp`: `using Tick = uint64_t;` and `struct ChangeTicks { Tick current; Tick lastRun; };`.
- Produces, on `detail::Column`: `Tick* ticks`, `Tick largestTick`; `void markRows(uint32_t firstRow, uint32_t rowCount,
  Tick tick) noexcept` (row ticks only); `void raiseLargestTick(Tick tick) noexcept` (plain max); `void markRow(uint32_t
  row, Tick tick) noexcept` (row tick, then the largest through `std::atomic_ref`).
- Produces, on `detail::Table`: `uint32_t pushUninitialized(Entity entity, Tick tick)`; `void appendBlock(std::span<const
  Entity>, std::span<const std::byte* const>, Tick tick)`.
- Produces, on `World`: `Tick changeTick() const noexcept`; `Tick advanceChangeTick(uint32_t count)`; `template <class T>
  Tick changeTickOf(Entity entity) const`; `template <class T> T& get(Entity entity, Tick tick)`; `template <class T> T*
  tryGet(Entity entity, Tick tick) noexcept`; `const void* tryGetById(Entity, ComponentId) const noexcept`.
- Produces, on `WorldTestAccess`: `static void setRowTick(World&, Entity, ComponentId, Tick)`, which writes the row tick
  and leaves the largest tick alone.

- [ ] **Step 1: Write the failing tests** in `change_detection.cpp`, registered as `oly_add_test(MODULE ecs NAME
  change_detection SOURCES change_detection.cpp)`, with the components of `support/components.hpp`:

```cpp
TEST_CASE("a spawned row carries the World's change tick in every column") {
  oly::ecs::World world;
  world.advanceChangeTick(4);

  const oly::ecs::Entity entity = world.spawn(A{1}, B{2, 3});

  CHECK(world.changeTick() == 5);
  CHECK(world.changeTickOf<A>(entity) == 5);
  CHECK(world.changeTickOf<B>(entity) == 5);
}

TEST_CASE("get<const T> and a const query do not mark") {
  oly::ecs::World world;
  const oly::ecs::Entity entity = world.spawn(A{1});
  world.advanceChangeTick(1);

  static_cast<void>(world.get<const A>(entity));
  static_cast<void>(world.tryGet<const A>(entity));
  static_cast<void>(std::as_const(world).tryGetById(entity, oly::ecs::componentId<A>()));
  world.query<const A>().each([](const A&) {});

  CHECK(world.changeTickOf<A>(entity) == 1);
}
```

  And, each with its own world and the same shape:
  - `get<T> and tryGet<T> mark the row with the change tick`: after `advanceChangeTick(1)`, `world.get<A>(entity).value =
    2` leaves `changeTickOf<A>` at 2.
  - `get<T>(entity, tick) marks with the given tick`: after `advanceChangeTick(5)` (change tick 6), `world.get<A>(entity,
    4)` leaves 4.
  - `adding a tag marks every column the row keeps`: `spawn(A{1}, B{2, 3})`, `advanceChangeTick(1)`, `add(entity,
    Tag{})`: both `A` and `B` at 2.
  - `adding a component the entity has marks only that column`: `spawn(A{1}, B{2, 3})`, `advanceChangeTick(1)`,
    `add(entity, A{5})`: `A` at 2, `B` at 1. The same through a `CommandBuffer` and `flush`.
  - `the row that fills a hole keeps its ticks`: spawn `first` with `A`, `advanceChangeTick(1)`, spawn `second` with
    `A`, `destroy(first)`: `changeTickOf<A>(second) == 2`.
  - `ticks survive a table growing past its capacity`: 64 rows of `A` at tick 1, `advanceChangeTick(1)`, one more row:
    the first row is still at 1, the new one at 2.
  - `restore marks every restored row with the World's change tick`: image a world of 3 rows, `advanceChangeTick(2)` on
    a fresh world, restore it: every row at 3.
  - `checkInvariants reports a row tick above its column's largest tick` (in `invariants.cpp`): spawn `A` at tick 1,
    `advanceChangeTick(5)`, `WorldTestAccess::setRowTick(world, entity, componentId<A>(), 3)`; `checkInvariants(world,
    &why)` is false and `why` names `I-15`. The file also holds `static_assert(std::is_same_v<oly::ecs::Tick,
    uint64_t>)` (design §5, "Ticks are 64 bits").

  Death cases in `contract_death.cpp`, added to `CASES`: `change_tick_of_dead_entity` (`changeTickOf<A>` on a destroyed
  entity), `change_tick_of_missing_component` (`changeTickOf<B>` on an entity with `A` only), `get_with_future_tick`
  (`get<A>(entity, world.changeTick() + 1)`).

- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^ecs\.'`. Expected: build errors on `changeTick`,
  `changeTickOf`, `advanceChangeTick` and `setRowTick`.

- [ ] **Step 3: Implement.** Ticks live in one aligned array per column beside `data`, allocated, copied and freed in
  `reserve` and `releaseAll` with the values, and moved in `fillHole`. Every caller of `pushUninitialized` and
  `appendBlock` in `world.cpp` and `snapshot.cpp` passes `changeTick_`; `addById`'s in-place branch, `replaceNotifying`
  and `writeValues` call `markRow`. `get<T>`/`tryGet<T>` forward to the tick overloads with `changeTick_`, and mark only
  when `T` is not const. `changeTickOf<T>` asserts like `get` (`OLY_ASSERT` message with the operation, the entity and
  the type name). `checkArchetypes` gains a `checkTicks(archetype, why)` that fails with `I-15`. `changeTick_` is a plain
  `Tick` member, declared with the other counters (`iterating_`): it changes only between segments, on the frame thread.

- [ ] **Step 4: Run the tests.** `./spur test -R '^ecs\.'`. Expected: all pass, the existing `ecs` suites included (the
  fuzz checks I-15 after every operation).

- [ ] **Step 5: Document.** The ECS spec gets the I-15 row: "Every row tick of a column is at most the column's largest
  tick, which is at most the `World`'s change tick | A table skipped by `Changed<T>` although a row changed".
  `ecs.md:81` becomes present tense ("`restore` marks every restored row with the change tick") and the invariant range
  at `:85` becomes I-1 to I-15. `world-and-entities.md` documents `changeTick`, `advanceChangeTick`, `changeTickOf`, the
  tick overloads of `get`/`tryGet` and that a mutable `get` marks while `get<const T>` does not. Glossary: *change tick*.
  `CHANGELOG.md` `## Unreleased`, `### Added`: the ticks, the new `World` functions and I-15.

- [ ] **Step 6: Review and commit.** Run the `spec-conformance-reviewer` and `perf-reviewer` agents on the diff; the
  perf review checks that `addById`'s plain path and `moveEntity` keep their shape (the 2026-11-16 notes in
  `world.hpp`) and that `BM_FlushCoalesced` and the transition benchmarks do not regress by more than noise. Fix what they
  confirm, then:

```bash
./spur format engine/runtime/ecs/include/oly/ecs/tick.hpp engine/runtime/ecs/include/oly/ecs/detail/table.hpp engine/runtime/ecs/src/table.cpp engine/runtime/ecs/include/oly/ecs/world.hpp engine/runtime/ecs/src/world.cpp engine/runtime/ecs/src/snapshot.cpp engine/runtime/ecs/include/oly/ecs/detail/test_access.hpp engine/runtime/ecs/tests/change_detection.cpp engine/runtime/ecs/tests/contract_death.cpp engine/runtime/ecs/tests/invariants.cpp engine/runtime/ecs/tests/unit_table.cpp
git add engine/runtime/ecs docs/superpowers/specs/2026-10-16-ecs-archetype-spec.md docs/reference/cpp/world-and-entities.md docs/explanation/architecture/ecs.md docs/reference/glossary.md CHANGELOG.md
git commit -m "feat(ecs): keep a change tick per row and per column, marked on every mutable access of the World"
```

### Task 2: Queries mark, and `Changed<T>`

**Files:**
- Modify: `engine/runtime/ecs/include/oly/ecs/query.hpp`, `engine/runtime/ecs/include/oly/ecs/detail/query_cache.hpp`,
  `engine/runtime/ecs/include/oly/ecs/query_by_id.hpp`, `engine/runtime/ecs/include/oly/ecs/world.hpp` (`addFilter`,
  `QueryKey`, `query`), `engine/runtime/ecs/src/world.cpp` (`queryById`)
- Modify: `engine/runtime/ecs/tests/change_detection.cpp`, `engine/runtime/ecs/tests/contract_death.cpp`,
  `engine/runtime/ecs/tests/CMakeLists.txt`
- Modify: `docs/reference/cpp/queries.md`, `docs/reference/limits.md:18`, `CHANGELOG.md`

**Interfaces:**
- Consumes: Task 1's `Tick`, `ChangeTicks`, `Column::markRows`/`markRow`/`raiseLargestTick`, `World::changeTickOf`,
  `WorldTestAccess::setRowTick`.
- Produces: `template <class T> struct Changed {};` in `oly::ecs`. On `Query<Ts...>`, beside each existing method, an
  overload taking `const ChangeTicks& ticks` first: `each(ticks, F)`, `eachBlock(ticks, F)`, `single(ticks)`,
  `trySingle(ticks)`, `collectBlocks(uint32_t blockRows, const ChangeTicks& ticks, std::vector<RowBlock>&)` (no longer
  const), `eachIn(ticks, const RowBlock&, F)`, `eachBlockIn(ticks, const RowBlock&, F)`; and `bool hasChangedFilter()
  const noexcept`. `QueryCacheBase(std::atomic<uint32_t>* iterating, const Tick* changeTick)`. `MatchedTable<Ts...>`
  gains `uint16_t changedColumn` (`NoColumn` without a filter). `QueryById` takes `readCount` and its iteration marks the
  write columns with the `World`'s change tick.

- [ ] **Step 1: Write the failing tests** in `change_detection.cpp`. The proof of row 11:

```cpp
TEST_CASE("a Changed query skips a table whose largest tick is not newer than lastRun, without reading its rows") {
  oly::ecs::World world;
  const oly::ecs::Entity quiet = world.spawn(A{1});
  const oly::ecs::Entity moved = world.spawn(A{2}, B{0, 0});
  const oly::ecs::Tick lastRun = world.changeTick();
  world.advanceChangeTick(1);
  world.get<A>(moved).value = 3;
  // A row tick above its column's largest tick breaks I-15 on purpose: the query would visit the row if it read the
  // table's rows.
  oly::ecs::detail::WorldTestAccess::setRowTick(world, quiet, oly::ecs::componentId<A>(), world.changeTick());
  std::vector<oly::ecs::Entity> visited;

  world.query<const A>(oly::ecs::Changed<A>{}).each(oly::ecs::ChangeTicks{world.changeTick(), lastRun}, [&](oly::ecs::Entity entity, const A&) { visited.push_back(entity); });

  CHECK(visited == std::vector<oly::ecs::Entity>{moved});
}
```

  And:
  - `a Changed query visits only the rows changed since lastRun, across tables`: three rows in `{A}` and two in `{A, B}`
    at tick 1; `advanceChangeTick(1)`; write the second row of each table; `Changed<A>` with `lastRun = 1` visits those
    two, in table order.
  - `a Changed query marks only the rows it visits`: `query<A>(Changed<B>{})` over two rows of `{A, B}` where only one
    `B` changed, with `ChangeTicks{changeTick, 1}`: that row's `A` is at the change tick, the other's at 1.
  - `a mutable each marks every row it visits and its table's largest tick`: `query<A, const B>().each(...)` after
    `advanceChangeTick(1)`: every `A` at 2, every `B` at 1, and a `Changed<A>` query with `lastRun = 1` visits them all.
  - `eachBlock and single mark like each`: `eachBlock` marks every row of the spans; `single` marks its row.
  - `Changed is part of the key, and Changed<T> matches like With<T>`: `&world.query<const A>(Changed<B>{})` differs from
    `&world.query<const A>(With<B>{})`, and it matches only tables with `B`.
  - `the no-ticks each uses lastRun 0`: a `Changed<A>` query iterated with `each(F)` visits every row.
  - `eachIn with Changed visits the rows each visits`: `collectBlocks(2, ticks, blocks)` then `eachIn(ticks, block, F)`
    over every block, against `each(ticks, F)` on the same data: same entities, same order.
  - In `query_by_id.cpp`: `a QueryById iteration marks its write columns and not its read columns`.

  Death cases: `each_block_with_changed`, `single_with_changed`, `each_block_in_with_changed`.

- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^ecs\.'`. Expected: build errors on `Changed` and on the
  tick overloads.

- [ ] **Step 3: Implement.** `World::query` counts the `Changed` filters (`static_assert(count <= 1)`, and
  `static_assert(!std::is_empty_v<T>)` in `addFilter`), adds `T` to `with`, and passes `componentId<T>()` (or
  `NoComponent`) and `&changeTick_` to the query; `QueryKey` gains `ComponentId changed`. The row loop of a query with a
  filter:

```cpp
const Tick* changedTicks = table.column(matched.changedColumn).ticks + firstRow;

for (uint32_t row = 0; row < rowCount; ++row) {
  if (changedTicks[row] > ticks.lastRun) {
    markRow(table, matched, firstRow + row, ticks.current);
    callback(entities[row], std::get<Is>(columns)[row]...);
  }
}
```

  `markRow` stores only the mutable columns (`writes[Is]`), through `if constexpr`, so a query of const columns compiles
  to today's loop. Without a filter, the mutable columns get `markRows` over the range and `raiseLargestTick` before the
  loop. A table is skipped, in `each` and in `collectBlocks`, when `table.column(matched.changedColumn).largestTick <=
  ticks.lastRun`. `eachIn` and `eachBlockIn` never touch a largest tick: `collectBlocks` raised them.

- [ ] **Step 4: Run the tests.** `./spur test -R '^ecs\.'` and `./spur tsan-test`. Expected: all pass.

- [ ] **Step 5: Measure the hot path.** Run the `perf-reviewer` agent on the diff, with the `ecs/bench/iterate.cpp`
  benchmarks before and after: an unfiltered mutable `each` must keep its callback loop vectorized (the reviewer reads
  the assembly) and a const query must not change. Run the `spec-conformance-reviewer` agent. Fix what they confirm.

- [ ] **Step 6: Document.** `queries.md`: `Changed<T>`, the tick overloads, "changed since the given `lastRun`", what
  marks, and the methods that refuse `Changed<T>`. `limits.md:18` drops "no change detection" and gains: `Changed<T>`
  takes one type and one filter per query; it filters rows, not spans; it is not reachable from the C API or TS; a write
  through `olyComponentGet`, and so a TS `world.get`, always marks. `CHANGELOG.md` `### Added`.

- [ ] **Step 7: Commit.**

```bash
./spur format engine/runtime/ecs/include/oly/ecs/query.hpp engine/runtime/ecs/include/oly/ecs/detail/query_cache.hpp engine/runtime/ecs/include/oly/ecs/query_by_id.hpp engine/runtime/ecs/include/oly/ecs/world.hpp engine/runtime/ecs/src/world.cpp engine/runtime/ecs/tests/change_detection.cpp engine/runtime/ecs/tests/query_by_id.cpp engine/runtime/ecs/tests/contract_death.cpp
git add engine/runtime/ecs docs/reference/cpp/queries.md docs/reference/limits.md CHANGELOG.md
git commit -m "feat(ecs): mark the rows a mutable query visits, and filter a query by Changed<T>"
```

### Task 3: The `Engine` hands ticks to `Query` and `Lookup`

**Files:**
- Modify: `engine/runtime/app/include/oly/app/system_parameters.hpp` (`IsFilter`, `RunContext`, `Query`, `Lookup`,
  `SystemParameter<Query>`, `SystemParameter<Lookup>`), `engine/runtime/app/include/oly/app/parallel.hpp` (`runBlocks`),
  `engine/runtime/app/include/oly/app/engine.hpp` (`SystemEntry`), `engine/runtime/app/src/engine.cpp` (`PhaseRun`,
  `runSystem`, `runSlot`, `runSystems`)
- Create: `engine/runtime/app/tests/change_detection.cpp`; create `engine/runtime/app/tests/negative/
  each_block_with_changed.cpp`; modify `engine/runtime/app/tests/CMakeLists.txt`,
  `engine/runtime/app/tests/system_parameters.cpp`, `engine/runtime/app/tests/parallel_query.cpp`,
  `engine/runtime/app/tests/contract_death.cpp`
- Modify: `docs/reference/cpp/engine-and-systems.md`, `docs/reference/cpp/queries.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: Tasks 1 and 2.
- Produces: `RunContext::ticks` (`ecs::ChangeTicks`); `SystemEntry::lastRunTick` (`ecs::Tick`, 0 until the first run);
  `Lookup(ecs::World& world, ecs::ChangeTicks ticks)`; `bool Lookup<T>::changed(ecs::Entity) const requires
  (!detail::IsTag<T>)`, which is `world.changeTickOf<T>(entity) > ticks.lastRun`; `Lookup<T>::get`/`tryGet` mark with
  `ticks.current` through Task 1's tick overloads. `app::Query` accepts `ecs::Changed<T>` among its parameters, passes
  `context_->ticks` to every ecs call when it has a context, and its `eachBlock`, `eachBlockParallel`, `single` and
  `trySingle` require no `Changed` filter.

- [ ] **Step 1: Write the failing tests** in `app/tests/change_detection.cpp`, `oly_add_test(MODULE app NAME
  change_detection SOURCES change_detection.cpp SUPPORT engine/runtime/ecs/tests/support)`. The reader collects the
  entities it visits, per step, into a resource. The phase 3 spec's case:

```cpp
TEST_CASE("a Changed reader in UpdateBefore sees, in the next step, the write a system of Update made") {
  oly::ecs::World world;
  oly::app::Engine engine(world);
  const oly::ecs::Entity written = world.spawn(Health{1});
  world.spawn(Health{2});
  world.insertResource(Target{written});
  world.insertResource(Seen{});
  engine.addSystem<&collectChangedHealth>(oly::app::UpdateBefore{}, "collectChangedHealth");
  engine.addSystem<&raiseFirstHealth>(oly::app::Update{}, "raiseFirstHealth");

  stepTimes(engine, 3);

  const Seen& seen = world.resource<Seen>();
  CHECK(seen.perStep.at(0).size() == 2);
  CHECK(seen.perStep.at(1) == std::vector<oly::ecs::Entity>{written});
  CHECK(seen.perStep.at(2) == std::vector<oly::ecs::Entity>{written});
}
```

  `collectChangedHealth(Query<const Health, ecs::Changed<Health>>, Res<Seen>)` appends one vector per run;
  `raiseFirstHealth(Lookup<Health>, Res<const Target>)` writes `Target::entity`'s row every step; `stepTimes(engine,
  count)` runs `count` fixed steps through `frame`, like the other `app` suites. Step 0 sees both rows (spawned before
  any run, last-run tick 0). The same file holds:
  - `a reader sees no change in a step where nothing wrote`: the writer writes only in step 0; steps 1 and 2 see nothing.
  - `a system does not see its own writes in its next run`: one system with `Query<Health, ecs::Changed<Health>>` that
    writes every row it visits; its second and third runs visit nothing.
  - `an exclusive system does not see its own writes`: the same through `ecs::World&` and `world.get<Health>`, the reader
    a separate system with `Lookup<const Health>::changed`.
  - `Lookup::changed sees a write made in Update in the next step, and false when nothing wrote` (design §5).
  - `a system that did not run sees the writes of the steps it missed`: the reader restricted to a state (the helpers of
    `support/machines.hpp`) for steps 1 and 2 while the writer runs every step; at step 3 it sees the written row once.
  - `a restored world reads as changed to every system` (phase 2's duty): `Engine::restore` from a save of the
    `saves` fixture shape, then the first run of a `Changed<T>` reader visits every restored row.
  - In `system_parameters.cpp`: `Query<const Position, ecs::Changed<Velocity>> declares a read of Velocity`.
  - In `parallel_query.cpp`: `eachParallel with Changed visits the rows each visits, on 1 and 4 threads`, and `an
    unfiltered eachParallel marks every row of its blocks`.
  - Negative case `each_block_with_changed.cpp`: a system calling `eachBlock` on `Query<Health, ecs::Changed<Health>>`,
    registered like `write_through_const_query.cpp`.
  - Death case `lookup_changed_dead_entity`: `Lookup<const Health>::changed` on a destroyed entity, in a system.

- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^app\.'`. Expected: build errors on `Changed` in
  `app::Query` and on `Lookup::changed`.

- [ ] **Step 3: Implement.** `runSystems` sets `run.firstTick = world_.advanceChangeTick(segment.count)` and
  `run.firstSlot = segment.firstSlot` before each segment, on the frame thread, and calls `world_.advanceChangeTick(1)`
  after it. `runSlot` builds the ticks `{run.firstTick + (slot − run.firstSlot), entry.lastRunTick}` and, once the system
  ran, stores the current tick in `entry.lastRunTick` (only the slot's own thread writes it). `runBlocks` receives the
  ticks and passes them to `collectBlocks`, `eachIn` and `eachBlockIn`. `SystemParameter<Query>::declare` adds a read of
  `T` for each `ecs::Changed<T>` in the filter list.

- [ ] **Step 4: Run the tests.** `./spur test -R '^app\.'`, `./spur tsan-test`, then the whole `./spur test`.
  Expected: all pass.

- [ ] **Step 5: Document.** `engine-and-systems.md`: a system's tick and last-run tick, "changed since this system last
  ran", that a system that did not run keeps its last-run tick, that an exclusive system's writes carry its own tick,
  and that a handler, hook, task or observer writes with the `World`'s change tick. `queries.md`: `Changed<T>` on a
  system's `Query`, `Lookup::changed`, and that `Changed<T>` declares a read of `T`. `CHANGELOG.md` `### Added`.

- [ ] **Step 6: Review and commit.** `spec-conformance-reviewer` and `perf-reviewer` on the diff (`parallel.hpp` and the
  dispatch). Then:

```bash
./spur format engine/runtime/app/include/oly/app/system_parameters.hpp engine/runtime/app/include/oly/app/parallel.hpp engine/runtime/app/include/oly/app/engine.hpp engine/runtime/app/src/engine.cpp engine/runtime/app/tests/change_detection.cpp engine/runtime/app/tests/system_parameters.cpp engine/runtime/app/tests/parallel_query.cpp engine/runtime/app/tests/contract_death.cpp engine/runtime/app/tests/negative/each_block_with_changed.cpp
git add engine/runtime/app docs/reference/cpp/engine-and-systems.md docs/reference/cpp/queries.md CHANGELOG.md
git commit -m "feat(app): give each system a change tick and its last run, and add Changed<T> and Lookup::changed"
```

### Task 4: Reads that must not mark, and the outside writers

**Files:**
- Modify: `plugins/essentials2d/native/src/observers.cpp:15-38`, `plugins/essentials2d/native/src/plugin.cpp:74`, the
  same lines of `plugins/essentials3d/native/src/`, `plugins/inspector/native/src/plugin.cpp:168`
- Modify: `engine/runtime/capi/include/oly/capi/c_api.h` (the comments of `olyComponentGet` and `olyQueryBegin`),
  `engine/runtime/capi/tests/c_api.cpp`
- Modify: `plugins/inspector/native/tests/fields.cpp`
- Modify: `engine/testing/fixture/systems.cpp`, `engine/testing/tests/wasm/query.test.ts` (and the fixture's TS
  declarations of its C functions, next to `fixtureSumPositionX`)
- Modify: `docs/reference/c-api.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: Tasks 1 and 2.
- Produces: the fixture C functions `fixtureMarkChanges(OlyWorld*)` (stores the change tick and advances it by one) and
  `uint32_t fixtureCountChangedPositions(OlyWorld*)` (the rows of a `Changed<game::Position>` query since the stored
  tick).

- [ ] **Step 1: Write the failing tests.**
  - `c_api.cpp`: `olyComponentGet marks the component` (the row's `changeTickOf` equals the change tick after
    `advanceChangeTick(1)`), and `olyQueryBegin marks its write columns, not its read columns`.
  - `fields.cpp`: `a write through the inspector marks the component, and listing the rows does not` (phase 2's duty).
  - `query.test.ts`: `a write through a TS column view is a change to C++`: spawn 6 movers (`spawnMovers`, half with
    `Enemy`), `fixtureMarkChanges`, write `Position` through `query({ write: [Position], with: [Enemy] })`,
    `fixtureCountChangedPositions` returns 3.
  - The essentials reads are pinned by Task 5's tests; no test here.

- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^(capi|inspector)\.'` and `./spur games-test -R
  '^ts\.testing'`. Expected: the inspector listing test fails (it marks through the mutable `tryGetById`); the TS test
  fails to build without the fixture functions. The C API tests may already pass through Tasks 1 and 2: they pin the
  path.

- [ ] **Step 3: Implement.** Every read in the essentials observers and `plugin.cpp:74` becomes `tryGet<const T>`; the
  inspector listing reads through `std::as_const(world).tryGetById`. The `c_api.h` comments say that `olyComponentGet`
  and a write column of `olyQueryBegin` mark the component as changed. The fixture functions use `world.query<const
  game::Position>(oly::ecs::Changed<game::Position>{})` with the stored tick as `lastRun`.

- [ ] **Step 4: Run the tests.** `./spur test`, `./spur games-test`. Expected: all pass.

- [ ] **Step 5: Document and commit.** `c-api.md`: the same two sentences as the header. `CHANGELOG.md`: under
  `### Changed`, that `olyComponentGet` and a write column mark.

```bash
./spur format plugins/essentials2d/native/src/observers.cpp plugins/essentials2d/native/src/plugin.cpp plugins/essentials3d/native/src/observers.cpp plugins/essentials3d/native/src/plugin.cpp plugins/inspector/native/src/plugin.cpp plugins/inspector/native/tests/fields.cpp engine/runtime/capi/tests/c_api.cpp engine/testing/fixture/systems.cpp
git add plugins/essentials2d plugins/essentials3d plugins/inspector engine/runtime/capi engine/testing docs/reference/c-api.md CHANGELOG.md
git commit -m "fix(plugins): read components without marking them, and test that C API and inspector writes are changes"
```

### Task 5: Incremental `propagateTransforms`

**Files:**
- Modify: `plugins/essentials2d/native/src/propagation.cpp`, `plugins/essentials3d/native/src/propagation.cpp`
- Modify: `plugins/essentials2d/native/tests/transforms.cpp`, `plugins/essentials3d/native/tests/transforms.cpp`
- Modify: `plugins/essentials2d/native/include/oly/essentials2d/plugin.hpp:41` and the 3d one (the comment on when the
  plugin writes `WorldTransform`), the essentials pages under `docs/` that say propagation recomputes every entity
  (find them with `grep -rn "propagat" docs/reference docs/explanation`), `CHANGELOG.md`

**Interfaces:**
- Consumes: `app::Query` with `ecs::Changed<T>`, `Lookup::changed`, `Lookup<T>::get` marking (Task 3).
- Produces: `propagateTransforms` with the parameters `Query<WorldTransform, Without<Parent>, Changed<Position>>`,
  the same for `Rotation` and `Scale`, `Query<const Position, WorldTransform, Without<Parent>,
  Changed<WorldTransform>>`, the same for `Rotation` and `Scale`, `Res<detail::Hierarchy>`, `Lookup<WorldTransform>`,
  `Lookup<const WorldTransform>`, `Lookup<const Position>`, `Lookup<const Rotation>`, `Lookup<const Scale>`,
  `Lookup<const Parent>` (13 parameters, under the 16 of `MaxSystemParameters`).

- [ ] **Step 1: Write the failing tests** in both `transforms.cpp`. A probe system in `UpdateAfter`,
  `collectRecomputed(Query<const WorldTransform, ecs::Changed<WorldTransform>>, Res<Recomputed>)`, records the entities
  propagation recomputed in the step (`UpdateAfter` runs after the Propagation phase):

```cpp
TEST_CASE("moving only a root recomputes its subtree and nothing else") {
  Fixture fixture;
  fixture.world.insertResource(Recomputed{});
  fixture.engine.addSystem<&collectRecomputed>(UpdateAfter{}, "collectRecomputed");
  const Tree moved = spawnTree(fixture.world, 3);
  const Tree still = spawnTree(fixture.world, 3);
  fixture.step();
  fixture.step();
  fixture.world.get<oly::essentials2d::Position>(moved.root).x += 1;

  fixture.step();

  CHECK(sorted(fixture.world.resource<Recomputed>().lastStep) == sorted(moved.all()));
  CHECK(fixture.world.get<oly::essentials2d::WorldTransform>(moved.leaf).x == doctest::Approx(4));
}
```

  `spawnTree(world, depth)` spawns a root at `Position{0, 0}` and one child per level at `Position{1, 0}` under the
  previous one; `Tree` holds the root, the leaf and every entity. The second `step` before the write lets the probe's
  own first run (which sees everything) pass. The same files hold:
  - `removing a child's Rotation recomputes it`: a child with `Rotation{0.5f}` under a root rotated by `HalfTurn`;
    remove the child's `Rotation`; after the step its `WorldTransform` angle equals the root's, and it is in
    `lastStep`.
  - `a root whose Position changed keeps its Rotation`: a root with `Position` and `Rotation{0.5f}`; only `Position`
    changes; the angle stays 0.5.
  - `incremental propagation equals a full recompute over random changes`: two fixtures built with the same seed, a few
    trees of depth 3 plus roots with and without `Rotation`/`Scale`; for 200 steps, the same random operations on both
    (write a `Position`, `Rotation` or `Scale`, add or remove `Rotation`, re-parent a child to another root, destroy a
    leaf), and in the second fixture a system in `Update` that writes every `Position` through a mutable `Query`, which
    forces a full recompute. After each step, every entity's `WorldTransform` is equal bit for bit
    (`std::memcmp`) in both. Use `std::mt19937` with a fixed seed.
  - `a child under a parent without WorldTransform is recomputed every step` (the group case of `transforms.cpp:165`).

  The 3d files get the same cases with their types (`Rotation` is a quaternion there).

- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^essentials(2|3)d\.'`. Expected: the "only its subtree"
  case fails (today every entity is recomputed), the others may pass.

- [ ] **Step 3: Implement** the decisions of this plan ("`propagateTransforms` roots" and "children"). The touch queries
  get one comment at the point of risk, since an empty callback looks removable: visiting a mutable row is what marks it,
  and these passes carry a local change into `WorldTransform`'s tick for the passes below.

- [ ] **Step 4: Run the tests.** `./spur test`, then the Enxame:

```bash
./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'
```

  Expected: all pass, with no recorded hash changed (Global Constraints; the Enxame hash does not fold
  `WorldTransform`, so a change there means the marking touched gameplay).

- [ ] **Step 5: Document and commit.** The plugin headers and pages say that propagation recomputes the roots whose
  local components or `WorldTransform` changed and the children of a recomputed parent. `CHANGELOG.md` `### Changed`.

```bash
./spur format plugins/essentials2d/native/src/propagation.cpp plugins/essentials3d/native/src/propagation.cpp plugins/essentials2d/native/tests/transforms.cpp plugins/essentials3d/native/tests/transforms.cpp plugins/essentials2d/native/include/oly/essentials2d/plugin.hpp plugins/essentials3d/native/include/oly/essentials3d/plugin.hpp
git add plugins/essentials2d plugins/essentials3d docs CHANGELOG.md
git commit -m "perf(essentials): propagate transforms only from what changed since the last run"
```

### Task 6: Close phase 3

**Files:**
- Modify: `docs/reference/benchmarks/enxame/README.md` (the phase 3 section), `docs/explanation/architecture/decisions.md`
  (one row), the roadmap's acceptance matrix only if it records row status

- [ ] **Step 1: Run every suite.**

```bash
./spur test
./spur tsan-test
./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'
./spur games-test
./spur native-games-test
./spur windows-test
./spur consumer-test
./spur format-check
```

  Expected: all pass. `windows-test` and `games-test` also prove that `std::atomic_ref<Tick>` is lock-free on MinGW and
  Emscripten (the `static_assert` of Task 1); if one fails there, stop and report.

- [ ] **Step 2: Measure row 2**, with the measurement override (8 CPUs) as in plan 3a:

```bash
ENXAME_THREADS=8 sh games/enxame/compare/compare.sh 5eec212 HEAD
```

  Expected: S1 at 100 000, 10 repetitions, step p50 ratio ≤ 0.35. Record the p50 ratio, the absolute p50, the p99 and
  `propagateTransforms`' own time beside plan 3a's 0.287. If the ratio is above 0.35, stop: the user decides (design
  §4.5's hypothesis was wrong). Record the other scenarios' ratios, not gated.

- [ ] **Step 3: Write it down.** The Enxame page gets "**Row 11**: `Changed<T>` skips unchanged tables
  (`ecs.change_detection`), and `propagateTransforms` recomputes only what changed, equal to a full recompute
  (`essentials2d.transforms`, `essentials3d.transforms`)" and the row 2 measurement of Step 2. `decisions.md`: a row
  "Change ticks are 64 bits", why: no wraparound code and no clamp pass that would make a step spike; consequence: 8 bytes
  per row per column.

- [ ] **Step 4: Check the docs and commit.**

```bash
./spur dev sh -c 'cd /app && ctest --test-dir build/debug-asan -R "oly.lint" --output-on-failure'
git add docs
git commit -m "docs(phase3): record rows 11 and 2 after change detection"
```

  Then a whole-branch review closes the plan.

## Not in this plan

- `Changed<T>` over resources (phase 5) and over sparse storage (phase 4), as the phase 3 spec §7 says.
- A read-only `olyComponentGet` for the C API and TS; the over-marking is written in `limits.md`.
- An exclusive system that wants `Changed<T>` through `ecs::World&` directly: it takes a `Query` parameter instead.
