# Oly — phase 4: archetype removal — design

Date: 2026-12-07. Written on `feature/engine-AAA` at `c585af6`, after plan 3c closed phase 3. Phase 4 of
`2026-11-24-aaa-roadmap-design.md` (called *the roadmap* below). Its gate is row 14 of the roadmap's acceptance matrix.

Marking as in the roadmap: **[user decision]**, **[author decision]**, **[fact]**, **[inference]**, **[hypothesis]**.

## 1. Intent

The `World` removes archetypes that stay empty, so a game whose entities keep making new combinations of components
(random enemy modifiers, row 14) does not grow without limit. Today archetypes are never removed (R-AR-1 of the ECS
spec; `decisions.md`, row "Archetypes never removed").

## 2. Scope: this phase changes the roadmap

The roadmap's phase 4 has three parts: sparse storage (row 12), native relations (row 13) and archetype removal
(row 14). This phase does only archetype removal **[user decision]**.

- Rows 12 and 13 move to a new phase, with no fixed place in the order; it is decided when another phase closes, as the
  roadmap already does for every phase **[user decision]**. Nothing later depends on them: phase 5 depends on 2 and 3,
  phase 6 on 3 and 5 **[fact]**, roadmap §5.
- Phase 4's gate becomes row 14 alone. This spec is where the change is written; the roadmap is not rewritten
  (`docs/superpowers/README.md`).
- `docs/reference/limits.md` (row "sparse storage, relations between entities, removal of empty archetypes | 4") is
  updated: removal is done; sparse storage and relations point to "a later phase".

### Decisions already taken for the relations phase

Taken in this brainstorm and kept here so the later phase starts from them; that phase's own spec may revisit them.

- **Storage:** a relation is a component in the source's table holding one `Entity`, declared as a relation in the `.oly`
  with a policy for when the target is destroyed (`remove` or `destroy`). The `World` keeps a reverse index per relation,
  target → sources. Changing the target does not change the archetype **[user decision]**. Rejected: the pair in the
  signature (flecs), one archetype per distinct target, against rows 12 and 14; and storage in the sparse set, which
  puts a lookup outside the table on `propagateTransforms`' path.
- **Only the target:** a relation carries no data besides its target; data sits in an ordinary component beside it
  **[user decision]**.
- **Proposed, not yet confirmed** **[author decision]**: one target per relation per source; the target changes only
  through a command (a mutable query or `Lookup` over a relation does not compile; the C API and the inspector refuse the
  write); policies applied at the flush, in entity index order; `world.sources<R>(target)` returns a span; `Parent`
  becomes `relation Parent on_target_destroy: destroy` and the `essentials` observers and `Hierarchy` lists go away,
  the cycle check stays in `essentials`; reverse indices are not saved, `restore` rebuilds them.
- Sparse storage was not settled. The open question: tags only (a bitset per tag) or data too.

## 3. Constraints found

- **[fact]** S8 as frozen in phase 0 cannot show the problem. It draws 8 modifier tags with probability 0.5 each
  (`games/enxame/native/workloads/s8_waves.hpp`, `games/enxame/native/waves.cpp`), so at most 2⁸ = 256 combinations. The
  recorded run holds 257 archetypes (256 plus the empty one) and 589 824 bytes of columns from wave 1 to wave 50
  (`docs/reference/benchmarks/enxame/5eec212-63dbe81-S8-2000.json`, `measures.waves`). For archetypes and column bytes,
  row 14's criterion, "stable memory after 50 waves", already holds on the current engine. Resident bytes do grow in the
  same record (about 5.23 to 5.66 MB on side A, 5.70 to 6.20 MB on side B), with no archetype or column growth behind it.
- **[fact]** Saving promises a continuation bit-equal to a game that was never saved, same row order and same random
  draws (`docs/explanation/save-and-reflection.md:23`, `decisions.md:54`), tested by
  `engine/testing/fixture/plugins/saves/saves_test.cpp:134`.
- **[fact]** A query's matched list is in two orders today: a query created before an archetype gets it appended by
  `onArchetypeCreated`; a query created after walks `componentIndex_`, a `SmallMap` sorted by archetype id. Without
  removal both are creation order. With id reuse they would differ.
- **[fact]** There is no engine-level `World` hash. `worldHash` is Enxame code (`games/enxame/native/world_hash.cpp`): it
  sorts entities by index and names every tag by hand.
- **[fact]** The inspector lists archetypes and then pages one by its position in `WorldImage`, across separate calls
  (`plugins/inspector/native/src/plugin.cpp`).
- **[fact]** Code that assumes no removal: `archetypeCount()` returns `archetypes_.size()`; `stats()` dereferences every
  slot; `World::restore` asserts `archetypes_.size() == 1`; `snapshot.hpp` and
  `docs/reference/contract/save-and-restore.md:15` say "creation order".
- **[fact]** The harness already records, per wave, the archetype count, live entities, column bytes and resident bytes
  (`games/enxame/native/headless.cpp:165-178`).
- **[fact]** Where an archetype is referenced today: `World::archetypes_` (owning vector, index = `ArchetypeId`),
  `bySignature_`, `componentIndex_` (per component, archetype id → column), the `addEdges` and `removeEdges` of every
  other archetype (`Edge::target`), `jumpEdges_` (keyed by `(source.id << 32) | destination.id`), every query cache
  (`MatchedTable::archetype`, `MatchedTableById::archetype`), `EntityRecord::archetype` (only for live entities, so never
  an empty archetype), and `WorldImage` (archetypes in creation order) (`engine/runtime/ecs/include/oly/ecs/world.hpp:90-110`,
  `detail/archetype.hpp`, `detail/query_cache.hpp`, `detail/entity_store.hpp`, `snapshot.hpp`).
- **[fact]** `findOrCreate` announces a new archetype to every cached query through `onArchetypeCreated`
  (`engine/runtime/ecs/src/world.cpp:342-364`); there is no reverse announcement.
- **[fact]** The archetype with id 0 is the empty signature, which `root()` returns (R-AR-3, `world.cpp:337`).
- **[fact]** The phase 3 spec §7 says an archetype is removed at a flush, never during an iteration, so blocks and
  column ticks leave with the table. This design keeps "never during an iteration" and replaces "at a flush" with "in a
  collection, outside any flush" (§5.3).
- **[fact]** A system's queries iterate tables in the order of the query's matched list, and the parallel query's block
  list is in table order, then row order (phase 3 spec §5). Enxame systems draw random numbers in row order
  (`games/enxame/native/horde.cpp`).
- **[fact]** The changes touch `world` and `archetype`: `checkInvariants` must cover them and the
  `spec-conformance-reviewer` and `perf-reviewer` agents run (`CLAUDE.md`).

## 4. Approaches

**How row 14 is measured.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| a | A new S8 variant whose waves keep making combinations never seen before; S8 stays frozen | proves the problem the row names: without removal the archetypes and memory grow every wave; one more workload to keep | **chosen [user decision]** |
| b | Same S8, new criterion: after each wave the empty archetypes leave and the column bytes fall near zero | no new workload; proves removal happens, not that it is needed | rejected |
| c | Measure S8 wave by wave before deciding | the recorded run already answers it (§3) | rejected |

**When an empty archetype is removed.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| a | Automatically, at the end of a step, once it has been empty for at least K collections; K in `EngineConfig`, 0 turns removal off | deterministic (counts collections, not time); an archetype that empties and refills from step to step (S3's status combinations) is not rebuilt each step; the game does nothing | **chosen [user decision]** |
| b | Automatically, at the end of the flush that empties it | simplest, returns memory first; archetypes that oscillate are destroyed and rebuilt constantly, with their edges and query entries | rejected |
| c | Only when the game calls a `World` method | no hidden cost; row 14 would depend on game code, and a game that forgets grows | rejected |

## 5. The design

### 5.1 The scenario

- **S8w** (name left to the builder) is a variant of S8 in which each wave draws its modifiers from a window of a larger
  pool of modifier tags, the window moving every wave, so each wave makes combinations no earlier wave made
  **[user decision]** on the shape, **[author decision]** on the window. The pool size, the window and the probability
  are the builder's, under one condition: on the engine without removal, the archetype count and the column bytes must
  grow over the 50 waves, and the growth must be visible in the per-wave record.
- S8 itself stays as frozen (roadmap rule 7) and keeps being measured as a ratio against phase 0.
- **The baseline of S8w is the commit before the first engine change of this phase, not the phase 0 commit**
  **[author decision]**. The game code of the phase 0 commit (`5eec212`) cannot express S8w, and building today's game
  against that engine is not possible across phases 1 to 3. This is the treatment roadmap rule 5 gives a blocked
  scenario: the baseline is taken in the phase that needs it, before that phase changes anything else. Row 14 is a
  functional criterion, so it needs no ratio.

### 5.2 Gate

- **Row 14.** On S8w over 50 waves, with removal on at the default K: the live archetype count and the column bytes stop
  growing. Concretely, the maximum over waves 26 to 50 is at most the maximum over waves 1 to 25, for both measures
  **[author decision]**: a test that a later half never exceeds the earlier half fails on any steady growth and passes on
  a bounded curve. The same run with removal off (K = 0) is recorded beside it and must grow; if it does not, S8w does
  not prove the row and the plan must widen it before the gate counts.
- **Resident bytes are recorded per wave, not gated** **[author decision]**. They grow in today's S8 with flat archetypes
  and columns (§3), so they measure the allocator and other structures, not archetypes; WSL2 makes them noisy too
  (roadmap rule 4). The phase 4 section of the benchmark page records them for S8 and S8w, with and without removal,
  and says whether removal changes their slope.
- **No regression.** S1 to S8 (S4 and S7 as today) are measured as p50 ratios against phase 0, beside phase 3's numbers,
  as every phase does. Not gated **[author decision]**: removal runs once per step over empty archetypes only, so a
  cost visible in S1 or S3 is a finding to explain, not a failure. S3 at the default K must show zero removals per step
  in steady state; this one is checked, because it is what approach (a) promises over (b).

### 5.3 Removal in the `World`

- **The `ecs` layer knows collections, not steps** **[author decision]**: `World` gains a call that runs one
  collection (name left to the builder). Each call advances a collection counter; an archetype whose table becomes empty
  remembers the counter at that moment, and one that becomes non-empty forgets it. A collection removes every archetype
  empty for at least K collections, K passed by the caller. `app` calls it once per fixed step, as the last thing of
  `Engine::runFixedStep`: after the step's phases, `dispatchEvents` and `applyStateTransition`, since those can empty
  tables too **[author decision]**. It runs on paused steps as well: pausing does not stop the fixed step, and a
  collection that depends on the pause state would add one more input to keep equal across a save.
- **`EngineConfig` gains K** (name left to the builder), default 60 **[author decision]**: one second at 60 Hz, long
  enough that a combination which empties and refills within a few steps is kept. 0 never removes. 60 is also exactly
  one S8 wave (`stepsPerWave = 60`), so S8w's per-wave count may hold one or two waves of archetypes depending on where
  the count starts; the gate (§5.2) is indifferent to that.
- **What is never removed:** the archetype with id 0 (R-AR-3). An archetype is only removed when `iterating_ == 0`
  and outside a flush; a collection called inside either is a contract error (`OLY_ASSERT`).
- **What a removal clears** **[author decision]** on completeness, the order is the builder's: its entry in
  `bySignature_`; its entry in each `componentIndex_[c]` of its signature; every `addEdges`/`removeEdges` entry of other
  archetypes whose `target` is it (found through its own edges' targets, which is the inverse for single-component edges,
  plus a scan when that is not enough; the builder measures); every `jumpEdges_` entry with it as source or destination;
  its entry in every query cache's matched list (a new `onArchetypeRemoved`, the reverse of `onArchetypeCreated`); the
  observer flags need nothing. Then the archetype and its table are freed.
- **Ids** **[author decision]**: a removed archetype's slot in `archetypes_` is reused by the next created archetype, so
  the vector does not grow with the number of combinations ever seen. Reuse order is deterministic (the builder picks
  it, for example the lowest free id). An `ArchetypeId` therefore names an archetype only while it lives; `componentIndex_`
  and `jumpEdges_` are cleared on removal precisely so a reused id never meets a stale entry.
- **R-AR-1 changes** to: archetypes live in `std::vector<std::unique_ptr<Archetype>>`; the pointer is stable until the
  archetype is removed, which happens only in a collection. `decisions.md`'s row "Archetypes never removed" is replaced
  by a row for removal after K idle collections, with what it costs (a pass over empty archetypes per step, query
  caches and edges updated on removal) and what it gives (bounded archetypes and memory). `docs/explanation/architecture/ecs.md`
  loses "Archetypes are never removed, so pointers are stable".
- **Invariant** **[author decision]**: a new I-16, checked by `checkInvariants`: no `bySignature_` entry, `componentIndex_`
  entry, edge target, `jumpEdges_` key or query cache entry names an archetype that is not in `archetypes_`; every free
  slot of `archetypes_` is in the free id list exactly once; an archetype that is non-empty has no "empty since" mark.
- **Cost of the pass** **[author decision]**: the collection must not walk every archetype every step. It keeps the
  empty archetypes in their own list (entered when a table becomes empty, left when it fills), so a collection costs
  O(empty archetypes), and nothing when there are none. **[hypothesis]** this keeps S1, whose archetypes are never empty,
  inside its noise; the no-regression ratios check it.

### 5.4 Determinism

- Removal depends only on the collection counter and on which tables are empty after a step, both equal on 1 and N
  threads and on `native` and `web` **[inference]**.
- **Iteration order is a function of the `World`'s state** **[author decision]**, required by §5.5: every query's
  matched list (typed and `QueryById`) is kept sorted by `ArchetypeId`, so a query created before an archetype and one
  created after it visit tables in the same order, and a restored `World` with the same ids iterates like the original.
  `onArchetypeCreated` inserts in place instead of appending and `onArchetypeRemoved` erases; both are cold. The parallel
  query's block list follows the matched list, so its order follows too. This touches `query*`, so the two review agents
  run on it.
- Without removal, ids are creation order, so the sorted list equals today's list **[inference]**: S1 to S8 iterate as in
  phase 3. A reused id can put a recreated archetype before older ones, so with removal on the order of random draws in
  the Enxame may differ from phase 3, and S5's hash may change value **[inference]**. Row 3 keeps its meaning: the same
  hash on 1 and N threads, `native` and `web`. A new value is recorded with this reason in the phase 4 section of the
  Enxame benchmark page, and the `enxame.hash.*` tests take it.
- The docs say the order in which a query visits tables is ascending archetype id, and that ids are reused
  **[author decision]**.

### 5.5 Save and restore

- **A restored game continues bit-equal to one never saved, with removal on** **[user decision]**. The promise of
  `docs/explanation/save-and-reflection.md:23` stands.
- So the image carries everything removal reads **[author decision]** on the list: each live archetype's id, the free
  id list in its reuse order, the collection counter, and each empty archetype's "empty since" mark. `restore` puts
  every archetype back at its id, leaves the free slots empty, and restores the counter and the marks. Empty archetypes
  are saved like any other. The format version advances; an image of the previous version restores with ids in its
  listed order, no free ids, the counter at 0 and every empty archetype marked at 0.
- "Creation order" in `snapshot.hpp` and `docs/reference/contract/save-and-restore.md` becomes "ascending id".
  `World::restore`'s assert that only the root exists stays: it is about the target `World`, not the image.
- The check is the existing saves fixture test (`saves_test.cpp:134`) extended: save with removal on, at a point where
  an archetype is empty and not yet removed and an id is free, then continue both worlds past the removal and a
  recreation that reuses the id; their Enxame-style hashes and query orders stay equal.

### 5.6 Other environments and API

- C API and TS **[author decision]**: the engine configuration they already expose gains K; nothing else. `web` keeps
  building and passing its tests (roadmap rule 2).
- Public API: the `World` collection call, the `EngineConfig` field, the changed R-AR-1 contract. Each goes to `docs/`
  and `CHANGELOG.md` `## Unreleased` in the same change (`CLAUDE.md`). Pointer stability changing is a breaking note:
  code holding an `Archetype*` outside the `World` (none outside `ecs` today **[inference]**) must not.
- `diagnostics`: `archetypeCount()` and `stats()` count and walk live archetypes only, skipping free slots.
- **The inspector is adapted** **[author decision]**: it pages an archetype by id and checks the signature `list()`
  returned; if the archetype was removed or the id reused between the two calls, `page` returns an empty page that says
  the list is stale, never another archetype's entities. Its C API and TS client get the same rule.
- Enxame's `worldHash` names the new S8w tags, so a hash over S8w sees them.

## 6. Verification

| What | How | Where it runs |
|---|---|---|
| Row 14: S8w stops growing with removal on, grows with it off | the per-wave record of S8w at the default K and at K = 0, written to the phase 4 section of the Enxame benchmark page | the Enxame harness, release build, on the host with `compare.sh` or a single run |
| S8w baseline before any engine change | the same record at the commit before the phase's first engine change | the first task of the plan |
| S3 does not churn | removals per step in S3 at the default K, zero in steady state | the Enxame harness |
| No regression | p50 ratios of S1 to S8 against phase 0, recorded | `sh games/enxame/compare/compare.sh 5eec212 <head>` with the measurement override |
| Removal clears every reference | `ecs` tests: remove, then recreate the same signature, a different one reusing the id, queries created before and after, edges in both directions, jump edges from a flush | `./spur test` |
| I-16 | `checkInvariants` after every collection in the `ecs` suites | `./spur test` |
| Contract | a collection inside an iteration or a flush dies | `contract_death`, through the `add-test-case` skill |
| Row 3 still holds | `enxame.hash.S5` and `enxame.hash.S5_threads8`, and the web S5 run | `./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'`; `sh games/enxame/web/s5.sh` |
| Save across a removal | §5.5's saves fixture test: the restored world and the original continue with equal hashes and equal query orders past a removal and an id reuse | `./spur test` |
| Query order | a query created before and one created after the same archetypes visit tables in ascending id, typed and by id, serial and parallel | `./spur test` |
| Inspector | a `page` after a removal or a reuse returns a stale page, not another archetype | `./spur test`, `./spur games-test` |
| Other environments | the existing suites | `./spur native-games-test`, `./spur windows-test`, `./spur games-test`, `./spur consumer-test` |
| ECS review | `spec-conformance-reviewer` and `perf-reviewer` on every change to `world`, `archetype`, `query*` | the agents |

## 7. Checked against the later phases

- **Sparse storage and relations (the new phase).** A sparse tag stays out of the signature, so removal is unaffected.
  A relation's reverse index names entities, not archetypes. Neither needs removal to change.
- **Phase 5 (resources and assets).** Resources are not in tables; nothing to do.
- **Phase 6 (extraction).** An extraction system holding per-archetype state must not keep an `Archetype*` across steps;
  the R-AR-1 change says so.

## 8. Left to the builder

- The exact names: the S8w scenario, the `World` collection call, the `EngineConfig` field, the invariant's wording.
- S8w's pool size, window and probability, under §5.1's condition.
- How edges into a removed archetype are found (inverse through its own edges, a scan, or a back-reference list), chosen
  by measurement.
- The id reuse order, provided it is deterministic.
- One plan or several; this author expects one.
