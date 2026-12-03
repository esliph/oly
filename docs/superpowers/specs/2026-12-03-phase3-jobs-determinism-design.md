# Oly — phase 3: jobs, determinism and change detection — design

Date: 2026-12-03. Written on `feature/engine-AAA` at `4dda633`, after phase 2d closed phase 2. Phase 3 of
`2026-11-24-aaa-roadmap-design.md` (called *the roadmap* below); its gate is rows 2, 3 and 11 of the roadmap's acceptance
matrix.

Marking: **[user decision]** was decided in the conversation; **[author decision]** was my choice while writing, which
the user may review; **[fact]** can be checked in the repository; **[inference]** follows from facts but was not run;
**[hypothesis]** needs a measurement or a build.

## 1. Intent

A step's work runs on several threads, and the result does not depend on how many: the same input gives the same
`World`, bit for bit, on 1 thread, on N threads, on `native` and on `web` **[user decision]**. A system can also ask
which rows changed, without visiting the tables where nothing did.

Why now: the Enxame's target is 100 000 enemies at 60 Hz, and one thread spends 13.8 ms per step on S1 at that size
(§3). Phase 1 built the access graph this phase schedules, and phase 2 built the exact snapshot that replay needs. Every
system written against a serial engine makes the threaded one harder to add.

## 2. Goals, non-goals, anti-goals

Goals:

- **Row 2.** S1 at 100 000 enemies, 8 threads: the step p50 is at most **0.35** of the phase 0 commit's p50 **[user
  decision]**. The speedup curve over 1, 2, 4 and 8 threads, the p99 and the absolute p50 are recorded, not gated.
- **Row 3.** S5's `World` hash after 10 000 steps is equal on 1 thread and on N threads on `native`, and on `web` on one
  thread **[user decision]**.
- **Row 11.** A query asks for the rows whose component changed since the system last ran, and tables with no change
  are skipped without visiting their rows **[user decision]** on granularity (§5.6).
- No behavior change: every scenario's `worldHash` equals the value recorded in phase 1 (the `enxame.hash.*` tests), on
  1 thread and on 8.

Non-goals:

- Threads on `web`. It needs an Emscripten pthreads build and a page served with COOP and COEP headers; `web` runs the
  same scheduler on one thread, written in `limits.md` **[user decision]**.
- Work stealing. The pool has no per-worker deques (§4); §5.1 says when to come back to them **[user decision]**.
- Disjointness from query filters. Phase 1's rule stands: `With`/`Without` never separate two systems
  (`docs/reference/limits.md:11`) **[user decision]**.
- Parallel event handlers, state hooks, scheduled tasks and observers. They stay in their serial stages
  (phase 1 spec §5.7).
- Parallel flush. The flush stays serial; S3's `UpdateAfter` flush (135.8 µs) is not part of S1's path.
- `Changed<T>` from the C API and the TS client (§5.8).

Anti-goals (a result that does one of these fails even if it works):

- A result, an entity id or a hash that depends on the thread count, on the block a thread picked, or on timing.
- A block size derived from the thread count.
- A worker task that blocks on I/O or on another task (phase 5's async loading must not inherit it, §7).
- A 2D-only type or rule in `core`, `ecs` or `app` (roadmap rule 1).

## 3. Constraints and what the code does today

- **[fact]** Systems run one after another: `Engine::runSystems` walks `dispatch_[phase]` and calls each system, then
  flushes one shared `commands_` (`engine/runtime/app/src/engine.cpp:501-541`). Nothing in `engine/` or `plugins/`
  creates a thread.
- **[fact]** Phase 1 orders the appends (`Commands`, `Events`, `Tasks`) of one phase by the topological order with ties
  broken by name, and says "phase 3 keeps that order when it merges per-thread buffers"
  (`2026-11-26-phase1-declared-access-design.md:234-236`).
- **[fact]** `CommandBuffer::spawn` allocates the entity id from the `World`'s store at the call
  (`engine/runtime/ecs/src/command_buffer.cpp:210-215`), and systems keep that id: a child spawned with `Parent{parent}`
  (`plugins/essentials2d/native/tests/hierarchy.cpp:165-167`), an id stored in a resource
  (`plugins/essentials2d/native/tests/transforms.cpp:49`). The ids are deterministic only because spawns run in order.
- **[fact]** `Query::each`/`eachBlock` take an `IterationGuard` on the `World`'s `uint32_t iterating_`
  (`engine/runtime/ecs/include/oly/ecs/query.hpp:62-93`, `world.hpp:77`), a plain counter. Invariant I-11 says it is 0
  outside `each` and outside an observer (`2026-10-16-ecs-archetype-spec.md:383`).
- **[fact]** `Query::writes` is "unused in v1: reserved for the scheduler" (`query.hpp:48-49`); the ECS spec asks that
  the architecture allow chunks, parallelism and change detection "without changing the systems' API"
  (`2026-10-16-ecs-archetype-spec.md:7`).
- **[fact]** Baseline (`docs/reference/benchmarks/enxame/README.md:23`): S1 at 100 000 takes 13 836 µs at the p50, of
  which `moveHorde` is 12 419 µs, `rebuildSpatialHash` 1 309 µs and `propagateTransforms` 100 µs. **[inference]** With
  only `moveHorde` split over 8 threads, Amdahl gives about 12 419 / 8 + 1 309 + 100 ≈ 2 960 µs, a ratio near 0.22; the
  0.35 gate leaves room for overhead and noise.
- **[fact]** `moveHorde` writes `Res<game::Random>` inside its `each` when an enemy reaches the base and respawns on the
  border (`games/enxame/native/horde.cpp:54-65`). The random draws happen in row order.
- **[fact]** The baseline's noise rule says to gate on p50 and read p99 as context: one A/A pair of S1 at 10 000 reached
  a p99 ratio of 5.2 (`docs/reference/benchmarks/enxame/README.md:53`). Row 2 of the roadmap names the p99; this phase
  changes row 2's criterion to the p50, as roadmap §3 says a phase that changes a criterion must state **[user
  decision]**.
- **[fact]** `compare.sh` runs on the host and builds and runs both commits inside one `./spur dev` call
  (`games/enxame/compare/compare.sh:86-90`); it refuses two commits whose `games/enxame/native/workloads/` differ
  (`compare.sh:55`). The `moveHorde` code is outside that folder.
- **[fact]** The local `docker-compose` override the agent uses caps every container at 4 CPUs (the user's request, so a
  build never saturates the 12-core host). **[inference]** `std::thread::hardware_concurrency()` inside a container
  reports the host's 12 CPUs whatever the CPU quota, so a run under a quota must name its thread count.
- **[fact]** The Enxame builds for `native` only (`games/enxame/oly.env`: `OLY_ENVIRONMENT=native`), and a game has one
  environment in `oly`. Phase 0 left S5 on `web` to phase 3 (`2026-11-24-phase0-identity-baseline-design.md:342`).
- **[fact]** The Enxame's `worldHash` folds entity index and generation, `Position` and the game's components; it does not
  fold `WorldTransform` (`games/enxame/native/world_hash.cpp`). The only `std::sin`/`std::cos` on S5's path are in
  `essentials2d`'s `compose` (`plugins/essentials2d/native/src/compose.hpp:12-13`), which writes `WorldTransform`; the
  others are in the vehicles of S6 (`games/enxame/native/vehicles.cpp:12-13`). **[inference]** S5's hash depends on
  `sqrt` and arithmetic only, which IEEE 754 fixes bit for bit once contraction is off.
- **[fact]** No preset builds with ThreadSanitizer: `OLY_SANITIZE` is ASan plus UBSan (`cmake/OlyOptions.cmake:7`), and
  TSan cannot be combined with ASan.
- **[fact]** `EngineConfig` holds `fixedHz`, `maxStepsPerFrame` and `maxEventRounds`
  (`engine/runtime/app/include/oly/app/engine.hpp:41-45`).
- **[fact]** Phase 2 hands this phase two duties: a `restore` is a change of every restored column, and an inspector
  write goes through a path change detection can mark (`2026-11-27-phase2-reflection-plugins-design.md:555-558`,
  `2026-12-02-phase2d-inspector-design.md:112`).
- **[fact]** Changes to `table`, `archetype`, `query*`, `command_buffer` or `world` keep `checkInvariants` covering them
  and go through the `spec-conformance-reviewer` and `perf-reviewer` agents (`CLAUDE.md`). Every part of this phase
  touches them.

## 4. Approaches

**Where the parallelism comes from.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| a | Split one query's rows across threads; systems with no conflict and no order also run side by side; phase 1's descriptor unchanged | reaches `moveHorde`, which is 90% of S1; horde and belts stay ordered, which costs nothing measured (S1 has no belts; `moveBeltItems` is 27 µs in S2) | **chosen [user decision]** |
| b | (a) plus disjointness from `With<X>`/`Without<X>` pairs | changes phase 1's descriptor and check; every pair that should overlap writes a `Without<>`; no measured gain | rejected |
| c | Systems side by side only | follows row 2's wording ("horde, projectiles and belts in parallel"), but S1 stays near 0.9 | rejected: misses the gate |

**How the job system is built.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | Own pool in `core` with a Chase-Lev deque per worker and work stealing | the roadmap's wording; the hardest concurrent code to write and review; solves contention among many small uneven tasks, which no scenario has | rejected for now |
| B | Own pool in `core`, no per-worker deques: a parallel query hands out blocks through one shared atomic counter; systems side by side come from a ready queue fed by the phase's graph | little concurrent code; dynamic balancing for the measured case; the API lets A replace the inside later without touching systems | **chosen [user decision]** |
| C | A fetched library (enkiTS or Taskflow), like Dear ImGui | stealing tested by others; `core` would depend on fetched code; limited hooks for per-job timing and block order; Emscripten pthreads support to check | rejected |

**Granularity of change detection.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| 1 | A tick per component per row, plus the largest tick per column of each table | one store per written row (100 000 against `moveHorde`'s 12 ms); answers "which entity changed"; skips unchanged tables | **chosen [user decision]** |
| 2 | One flag per column of each table | almost free; answers only "this table changed"; one write marks 100 000 rows | rejected |
| 3 | A list of changed entities | exact; a push and a dedupe per write, costly for bulk writes and hard with several writers | rejected |

**Entity ids under threads.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| i | Spawning stays serial: systems with `Commands` or `Tasks` never run side by side, and keep their dispatch order; a parallel block has commands without `spawn` and hands what it wants created to an output read after, in block order | ids equal to today's; no existing system changes | **chosen [user decision]** |
| ii | Provisional ids resolved at the merge | spawn anywhere; a provisional id cannot be stored in a component or resource, which breaks the parent/child pattern; remapping `Entity` fields through reflection is a project of its own | rejected |
| iii | `spawn` declares a write on the allocator | explicit; two unordered spawners become a registration error, so `waves`, `combat` and `factory` need new constraints | rejected |

**How the web checks the hash.** The S5 headless runner built with Emscripten and run in Node on one thread was chosen
**[user decision]** over threads on `web` now (pthreads, COOP/COEP: the most scope, on the environment that is not first
class) and over deferring `web`'s part of row 3 (cheaper, but a floating-point divergence would surface later, under
more code).

## 5. The design

The code below sketches the shape. Names and exact signatures are the builder's (§9).

### 5.1 The pool

- A fixed set of worker threads in `core`, created by the `Engine` and joined by its destructor **[author decision]**.
  `EngineConfig` gains the thread count; 0 means `hardware_concurrency()`, and 1 means no worker thread at all: every task
  runs inline on the calling thread. The calling thread always takes part, so N threads means N − 1 workers.
- The default is 1, so every existing test suite stays serial; the native host, the game template and the Enxame ask for
  the machine's cores, and a run under a CPU quota names its count **[user decision]**.
- The frame schedule (`Render`) stays serial on the thread that calls `frame`, because its systems call SDL, the GPU
  and Dear ImGui (`plugins/inspector_imgui/native/src/plugin.cpp:38`, `games/enxame/desktop/window_game.cpp:124-127`,
  the template's `draw`). Only the fixed step and the rebuild schedule use the pool. Phase 6 revisits it **[user
  decision]**.
- Two kinds of work, both fork–join inside one phase: the blocks of a parallel query, and the systems of a phase that
  run side by side (§5.3). A task never blocks on I/O or on another task.
- Blocks are handed out by one atomic counter per parallel query: each thread takes the next block until none is left.
- Return to approach A (stealing) when the per-job timing (§5.7) shows workers idle while a counter or the ready queue
  is contended, or when phase 6 brings simulation and render work side by side as many small tasks **[user decision]**.
- The Windows build (MinGW, run under Wine by `./spur windows-test`) needs `std::thread`. **[hypothesis]** The toolchain
  uses the POSIX thread model; the 3a plan checks it before the pool lands.

### 5.2 Parallel queries

- A system opts in per call: `Query` gains a parallel form of `each` (and of `eachBlock`) **[author decision]**. The
  serial `each` stays and stays the default, because a system's type does not prove that the body of its loop leaves
  captured state alone: `moveHorde` writes `Res<game::Random>` inside its loop (§3).
- A block is a fixed number of rows of one table, a constant of the engine; tables are never merged into one block. The
  block size never depends on the thread count, so the list of blocks, and their order (table order, then row order), is
  the same on any number of threads **[author decision]**.
- The callback receives the rows of the block and a block context. The block context gives commands without `spawn`
  (add, remove, destroy on existing entities), `Events` emission, and a typed output the system reads after the loop,
  block by block, in block order **[user decision]** for the missing `spawn`, **[author decision]** for the rest.
- The contract of the callback: it writes only the rows of its block (through the query's own references, or a
  `Lookup<T>` limited to entities of the block), and reads anything the system declared. A write to a captured resource
  or to another block's row is a data race; the TSan preset (§6) runs a test that would catch the common case, and the
  reference page says it plainly.
- After the loop, the per-block commands and events are appended to the system's buffers in block order, so the result
  equals the serial loop's.

```cpp
void moveHorde(Query<Position, With<Enemy>> enemies, Res<const SpatialHash> hash, Res<game::Random> random, const StepInfo& step) {
  enemies.eachParallel<Respawn>([&](BlockContext<Respawn>& block, Entity entity, Position& position) {
    if (reachedBase(position)) {
      block.output().push_back(Respawn{entity});

      return;
    }

    position = steer(position, *hash, step);
  });

  enemies.forEachOutput([&](const Respawn& respawn) {
    placeOnBorder(respawn.entity, random->state);
  });
}
```

- **[inference]** Moving the border draw out of the loop and doing it in block order draws the same numbers in the same
  order as today, so S1's work and every hash stay as in phase 0 and rule 7 needs no re-measure. The `enxame.hash.*`
  tests prove it on 1 and 8 threads.

### 5.3 Systems side by side

- Inside a phase, two systems with no conflict (phase 1's check) and no path between them may run at the same time.
  The ready queue releases a system when every system it must follow has finished **[author decision]**.
- A system with `Commands` or `Tasks` runs alone: no other system of its phase runs beside it, and the spawners keep
  their dispatch order, so entity ids and task handles are allocated in the order phase 1 fixed **[user decision]**.
  Running alone, not only apart from other spawners, is needed because `spawn` may grow the entity store
  (`engine/runtime/ecs/include/oly/ecs/detail/entity_store.hpp:30-43`) while a system beside it reads it through
  `Lookup<T>` or `isAlive`. A parallel query inside such a system still splits its rows: its blocks have no `spawn`
  (§5.2), so nothing allocates while they run. This is a scheduling rule, not a registration error: no game gains a
  constraint. The comment at `engine/runtime/app/include/oly/app/system_parameters.hpp:207` ("the entity store changes
  only at the phase's flush") is wrong for reservations and is corrected.
- Each system gets its own command and event buffers; the phase appends them in dispatch order before the flush, as
  phase 1 §5.5 says.
- Exclusive systems already conflict with every system of their phase, so they run alone.

### 5.4 Iteration guard

- The `World` stays read-only for structure during a phase: structural changes still go through the flush. What changes
  is that several queries iterate at once, from several threads.
- The builder chooses between an atomic `iterating_` and one guard held by the phase runner around the parallel
  section. Either way I-11 keeps its meaning (zero outside iteration and observers), `checkInvariants` covers it, and
  the TSan suite is clean.

### 5.5 Determinism across environments

- `-ffp-contract=off` on every target of the engine and of the Enxame, on `native` and on `web` **[user decision]**,
  through the CMake option the builder picks.
- The S5 headless runner builds with Emscripten and runs in Node on one thread. Its hash must equal the `native` hash on
  1 and on 8 threads.
- Engine-owned `sin`/`cos` are not added up front. **[inference]** S5's hash does not reach a transcendental function
  (§3). If the `web` hash differs, the 3b plan finds the first diverging step and fixes the cause it shows; an
  engine-owned math function is added only if a libm call is that cause **[author decision]**.

### 5.6 Change detection

- Each table keeps, per component column, a tick per row and the largest tick of the column **[user decision]**.
- **The tick is a change counter, not the step counter** **[author decision]**. The `World` holds a counter that
  advances once per system run. Each system gets its tick from its place in the dispatch order before the phase starts,
  so systems that run side by side get the same ticks on any thread count. Each system keeps the tick of its last run.
  A write made outside a system (an exclusive system, a handler, a hook, a task, an observer, the C API, a `restore`)
  takes the current counter, and the counter then advances, so the next system sees it. The step counter cannot be the
  tick: a reader in `UpdateBefore` would miss a write made in `Update` of the same step, a frame-schedule system runs
  zero or several times per step, and `restore` sets the step counter back (`engine/runtime/app/src/restore.cpp:342`).
- Ticks are not saved. After a `restore`, every restored column carries a tick newer than every system's last run, so
  every restored row reads as changed (phase 2's duty).
- The width of the tick and the wraparound rule are the builder's, under one requirement: a run longer than the counter's
  range still answers correctly (Bevy clamps old ticks periodically; a 64-bit counter is the other way out).
- **Marking lives in the `ecs` layer, on every mutable access** **[author decision]**: a mutable `Query` row, an
  `eachBlock` span (the whole block), the `World`'s non-const `get`/`tryGet` (so `Lookup<T>`, exclusive systems,
  handlers, hooks, tasks and observers are covered), `add`, a spawn, the C API's mutable `olyComponentGet` and a
  write-access column view from `olyQueryBegin` (`engine/runtime/capi/include/oly/capi/c_api.h:124,134`), and the
  inspector's writes (phase 2's duty). A row that moves between tables (an `add` or a `remove` of another component) is
  marked in every column it keeps, so removing `Rotation` makes the root's `WorldTransform` recompute. Const access never
  marks. Marking on access, not on a changed value, is forced: the engine cannot see whether `Position&` was assigned.
  Marking only on `app` parameters was rejected because `propagateTransforms` runs in every 2D and 3D game, TS ones
  included, and a path that does not mark would make it wrong in real games, not in the tests.
- The largest tick of a column is set once per system run, before its blocks are handed out, so parallel blocks write
  only their own rows' ticks.
- `Changed<T>` is a query filter: the query skips a table whose column tick is not newer than the system's last run,
  then checks the row ticks.
- "Changed" means since this system last ran, not since the last step **[author decision]**. For a system that runs
  every step the two are the same; a system in the frame schedule (phase 6's extraction) or one restricted to a state
  would otherwise miss the steps it did not run in.
- The consumer that proves the row is `propagateTransforms` in `essentials2d` and `essentials3d`: it recomputes the
  roots whose `Position`, `Rotation` or `Scale` changed, and the children of a recomputed parent **[author decision]**.
  Its result must equal a full recompute bit for bit. **[fact]** In the measured scenarios almost everything moves every
  step; the static ones are S2's 500 assemblers, so no ratio is expected to improve.

### 5.7 Timing per job

- Each system's timing keeps its wall time and adds, for a parallel query, the number of blocks and per-thread busy time;
  each record has the thread and the start and end time, not only a duration, so phase 7's timeline can draw it
  **[author decision]**.
- The Enxame harness writes them next to today's per-system times.

### 5.8 C API and TS

- The C API's engine configuration gains the thread count **[author decision]**.
- Script systems (TS) are exclusive, as in phase 1, so they run alone and on the calling thread.
- `Changed<T>` is not reachable from the C API or TS in phase 3, written in `limits.md`.

### 5.9 Measurement

- S1's gate: B (this phase) at 8 threads against A (phase 0, `5eec212`) on one thread, by `compare.sh`, 10 repetitions,
  release build. The S1 runner takes a thread count; the phase 0 binary has no such option, so `compare.sh` passes it to
  B only.
- Measurement runs get 8 CPUs through their own local override; builds and tests keep the 4-CPU cap **[user decision]**.
  `compare.sh` builds and runs in one container call today, so the 3a plan separates the build from the runs or shows
  why that is not needed.
- The 1, 2, 4 and 8 thread curve of S1 is recorded on B, and the other scenarios' ratios against phase 0 on 1 thread
  and on 8, not gated (rule 4).

### 5.10 What else changes

- The ECS spec: I-11 under several readers, and a new invariant that each column's largest tick is at least every row
  tick of it. Its R-*, I-* and NF-* entries change only through this spec, as the roadmap's §3 asks.
- `docs/`: the pages on systems, queries, the engine configuration and the C API; `limits.md` (threads on `web`,
  `Changed<T>` outside C++, the contract of a parallel callback); `decisions.md` gets a row for the pool without stealing
  and the serial spawn; `docs/explanation/architecture/ecs.md:81` is resolved; the Enxame page of
  `docs/reference/benchmarks/` gets a phase 3 section; `CHANGELOG.md` `## Unreleased`.

## 6. Verification

Every command below exists today, except the ones a plan creates before their first use, named as such.

| Criterion | Proof | Command |
|---|---|---|
| Row 2: S1 p50 at 8 threads ≤ 0.35 of phase 0 | `compare.sh` S1 at 100 000, 10 repetitions, 8 CPUs | `sh games/enxame/compare/compare.sh 5eec212 <head>` on the host, with the measurement override (3a) |
| Row 2: curve 1 → 8 threads, p99 and absolute p50 recorded | the phase 3 section of the Enxame benchmark page | same run |
| Row 3: same S5 hash on 1 and 8 threads, `native` | a new S5 hash test over the full 10 000 steps, at both thread counts; today only `enxame.replay_determinism` checks S5, over 2 500 steps (`games/enxame/cmake/game.cmake:102-104`) | `./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'` |
| Row 3: same S5 hash on `web`, one thread | the S5 runner built with Emscripten, run in Node, compared with the `native` value | created by the 3b plan, before its first use |
| Row 11: unchanged tables are not visited | an `ecs` test that counts the rows a `Changed<T>` query visits over tables where one changed | `./spur test` |
| Row 11: `propagateTransforms` incremental equals a full recompute | `essentials2d` and `essentials3d` tests over random changes | `./spur test` (`plugins/` builds in every non-Emscripten preset, `CMakeLists.txt:85-87`) |
| A restore and an inspector write are changes | `ecs` and `inspector` tests | `./spur test` |
| Every mutable path marks: `World::get`, a table move, the C API | `ecs` and `capi` tests; the TS fixture game writes a position through a column view and the incremental transform matches | `./spur test`; `./spur games-test` |
| A writer later in the step is seen by an earlier reader in the next step | an `app` test with a `Changed<T>` reader in `UpdateBefore` and a writer in `Update` | `./spur test` |
| No behavior change | every `enxame.hash.*` test on 1 and 8 threads. S8's recorded hash is the FNV offset basis (`games/enxame/cmake/game.cmake:96`), the hash of a world with no `Position` entity, so for S8 the proof is its end-of-run measures (live archetypes, column bytes) equal to phase 1's | the Enxame command above |
| No data race | a TSan preset and task running the `ecs`, `app` and pool suites, and one parallel-callback test | created by the 3a plan, before its first use |
| Invariants | `checkInvariants` after every flush in the `ecs` suites, ticks included | `./spur test` |
| Spawn order unchanged | an `app` test with two spawning systems and a parallel query, ids compared across thread counts | `./spur test` |
| Native host, Windows build | their suites | `./spur native-games-test`; `./spur windows-test` |
| C API and TS | the TS tests of the engine and of the fixture game | `./spur games-test` |
| The template game | create, build and test a game in local mode | `./spur consumer-test` |
| ECS review | `spec-conformance-reviewer` and `perf-reviewer` on every change to `table`, `query*`, `command_buffer`, `world` | the agents |

## 7. Checked against the later phases

- **Phase 4 (sparse storage, relations, archetype removal).** Sparse tags live outside tables, so a parallel query and
  `Changed<T>` over them are phase 4's to define; the block list stays a list of table rows. Removing an archetype
  happens at a flush, never during iteration, so blocks and column ticks go with the table. Relations cleared on destroy
  are flush work, which stays serial.
- **Phase 5 (resources and assets).** The pool's tasks never block, so async loading needs its own threads or a task kind
  that may wait; phase 5 decides. `Changed` over resources is phase 5's.
- **Phase 6 (extraction and `render2d`).** "Changed since this system last ran" lets an extraction system in the frame
  schedule see every step since the last frame. The frame schedule stays serial on the calling thread (§5.1); phase 6
  decides how render work leaves it. Simulation and render side by side may bring the many small tasks that
  reopen approach A (§5.1).
- **Phase 7 (release and profiler).** Timing records carry the thread and the start and end time (§5.7), which is what a
  timeline draws.

## 8. Split into plans

One spec, three plans, in this order **[author decision]**:

- **3a — jobs.** The pool, parallel queries with block contexts, systems side by side, serial spawning, the iteration
  guard, the TSan preset, timing per job, `moveHorde` on a parallel query, the measurement override and row 2.
- **3b — determinism across environments.** `-ffp-contract=off`, the S5 runner on `web`, row 3.
- **3c — change detection.** Ticks, `Changed<T>`, the restore and inspector duties, `propagateTransforms`, row 11.

## 9. Left to the builder

- The exact names: of the parallel `each`, of the block context and its output, of the thread count in `EngineConfig`
  and in the C API, of `Changed<T>`.
- The block size constant, picked by measurement on S1.
- The data structure of the ready queue.
- Atomic counter or phase-level guard for I-11 (§5.4).
- The CMake spelling of `-ffp-contract=off`, and how the S5 runner is built with Emscripten and run in Node.
- How the measurement override is named and kept out of git, and how `compare.sh` separates build from runs.
- How `propagateTransforms` tracks the children of a recomputed parent.
