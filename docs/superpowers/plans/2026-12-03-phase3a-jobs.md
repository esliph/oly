# Phase 3a — jobs Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The fixed step and the rebuild schedule run on several threads with a result equal bit for bit to one thread, and
S1 at 100 000 enemies on 8 threads takes at most 0.35 of phase 0's step p50 (row 2).

**Architecture:** A pool in `core` (`JobPool`: N − 1 workers, the calling thread takes part) runs fork–join jobs: the
blocks of a parallel query, handed out by one atomic counter, and the systems of a phase that may run side by side,
released by a ready queue fed by the phase's constraint graph. A system with `Commands` or `Tasks` (or an exclusive one)
runs alone, at its dispatch position, so entity ids are allocated in today's order. Each system records into its own
command buffer and event staging, which the phase appends in dispatch order before the one flush; each block records
into its own buffers, which the system appends in block order after the loop. The `World`'s iteration counter becomes
atomic.

**Tech Stack:** C++20 (`std::thread`, `std::atomic`, `std::mutex`), CMake ≥ 3.25, GCC 14 (ASan, UBSan, TSan), MinGW-w64
posix under Wine, Emscripten 3.1.74 (one thread), doctest, Docker through `./spur`, POSIX sh and Python 3 (the compare
scripts).

**Spec:** `docs/superpowers/specs/2026-12-03-phase3-jobs-determinism-design.md` (called *the spec*), plan 3a of its §8.
Plans 3b (determinism across environments) and 3c (change detection) are written after this one lands, against the code
it leaves. Read the spec before any task.

## Decisions this plan adds to the spec

The spec leaves these to the builder (§9) or does not cover them. **[author decision]** unless marked otherwise.

- **The pool** (`oly/core/job_pool.hpp`, `core/src/job_pool.cpp`):
  ```cpp
  namespace oly::core {
    // Fork-join work: several threads call tryRunOne at once until done() is true.
    class Job {
     public:
      virtual ~Job() = default;

      // Runs one piece and returns true, or returns false when no piece is ready now.
      virtual bool tryRunOne(uint32_t thread) = 0;
      virtual bool done() const noexcept = 0;
      // Hands out no new piece; done() becomes true once the pieces already started return.
      virtual void cancel() noexcept = 0;
    };

    class JobPool {
     public:
      // 0 means std::thread::hardware_concurrency(), or 1 when it reports 0.
      explicit JobPool(uint32_t threadCount);
      JobPool(const JobPool&) = delete;
      JobPool& operator=(const JobPool&) = delete;
      ~JobPool();

      uint32_t threadCount() const noexcept;
      // 0 on a thread that is not one of this pool's workers, 1..threadCount() - 1 on a worker.
      uint32_t currentThread() const noexcept;
      // Returns once job.done(). The calling thread works on the job too; a piece may call run again (nested).
      // The first exception a piece throws, on any thread, cancels the job and is rethrown here.
      void run(Job& job);
    };

    // Calls body(index, thread) once for each index in [0, count) on the pool's threads.
    template <class Body>
    void parallelFor(JobPool& pool, uint32_t count, Body&& body);
  }
  ```
  - `threadCount() == 1` starts no thread, and `run` calls `tryRunOne(0)` on the calling thread until `done()`.
  - The workers sleep on a `std::condition_variable` while no job is active; `run` publishes the job in an active list
    under a `std::mutex` and wakes them. A worker scans the active jobs from the newest (the most nested) to the oldest,
    and while a job is active but none of its pieces is ready it yields (`std::this_thread::yield()`) instead of
    sleeping: a ready queue releases pieces without telling the pool. Workers spin only inside a phase's fork–join.
  - `parallelFor`'s job hands out indices with one `std::atomic<uint32_t>` (`fetch_add`, relaxed) and counts the
    finished ones with an acquire–release counter; `cancel` stores `count` into the next index.
  - Under Emscripten without `__EMSCRIPTEN_PTHREADS__`, 0 resolves to 1 and a count above 1 is an `OLY_ASSERT` naming
    the operation (`JobPool: threadCount=%u needs threads, which this web build lacks`), and `Threads::Threads` is linked to
    `oly_core` on every other build only (`find_package(Threads REQUIRED)`), never with `-pthread` on the web.
  - **[fact]** The Windows cross-build uses `x86_64-w64-mingw32-g++-posix` (`cmake/toolchains/mingw-w64.cmake`), the
    posix thread model, so `std::thread` is there: the spec's §5.1 hypothesis is settled; Task 1 still runs the pool
    suite under Wine.
- **`EngineConfig::threadCount`**, `uint32_t`, default 1, declared after `maxEventRounds`. The `Engine` owns a
  `core::JobPool` built from it; `Engine::threadCount()` returns the pool's resolved count.
- **Who asks for the machine's cores** **[user decision]**: `native_host::Game`'s default `EngineConfig` becomes
  `oly::app::EngineConfig{.threadCount = 0}`, so the template game and the desktop Enxame get the cores; the Enxame's
  headless runner takes `--threads <n>` (0 or absent: the machine's cores). Every engine and plugin test suite stays on
  the default of 1.
- **Who runs alone.** `Access` gains `bool allocates`, set by `Commands` and `Tasks`; `conflictsBetween` ignores it, so
  no registration changes. A system with `allocates` or `exclusive` *runs alone*: every system before it in the phase's
  dispatch order has finished when it starts, and no system after it starts before it finishes. The runs-alone systems
  cut each phase into *segments*; a segment of several systems runs as one ready-queue job, a runs-alone system runs on
  the frame thread. **Why this and not "alone anywhere":** the entity ids and task handles are then allocated in
  dispatch order with no further rule, and phase 1's order of appends needs nothing more.
- **Ready queue** (`detail::PhaseJob`, in `app/src/phase_job.hpp`, a `core::Job`): per dispatch slot of the segment, the
  number of unfinished predecessors and the list of successors, both taken from `SchedulePlan::predecessorSlots` (new:
  `[phase][dispatch slot]` → the dispatch slots of the systems with a constraint edge to it, set expansion done) and
  restricted to the segment. Under one `std::mutex`: `tryRunOne` pops the ready slot with the smallest dispatch index,
  runs the system outside the lock, then releases its successors. **[inference]** Taking the smallest ready index on one
  thread reproduces the dispatch order exactly, because the dispatch order is a topological order of the same graph; so
  `threadCount() == 1` skips the job and walks the slots, with the same result.
- **Per-system buffers.** The `Engine` keeps, per `SystemId`, an `ecs::CommandBuffer` (from `world.commands()`, built
  when registration closes) and a `detail::EventStaging`. `RunContext::commands` is the system's buffer, and
  `Events<E>` writes to the system's staging. After the last system of a phase, the `Engine` appends every system's
  buffer to `commands_` and every staging to `queues_`, in dispatch order, then flushes `commands_` once, as today.
  - `ecs::CommandBuffer::append(CommandBuffer& source)`: moves every command of `source` after this buffer's, in
    recording order, through the same recording path as `add` (so the entity runs that `plan()` reads stay correct),
    relocating each non-trivial payload through its `TypeInfo`, moves `source`'s reserved spawns into this buffer's,
    and leaves `source` empty without destroying the relocated payloads. Both buffers must belong to the same `World`
    (`OLY_ASSERT`: `append: the buffers belong to different Worlds`).
  - `detail::EventStaging` (`oly/app/detail/event_queues.hpp`): one byte vector per `EventTypeId`;
    `push(EventTypeId type, const void* event, uint32_t size)`. `EventQueues::append(EventStaging& staging)` appends
    each type's bytes to that type's `pending` queue in type order and empties the staging, keeping its capacity.
    `Events<E>` holds a `detail::EventStaging*` instead of a `detail::EventQueues*`.
- **The atomic iteration counter** (spec §5.4: the builder chooses): `World::iterating_` becomes
  `std::atomic<uint32_t>`, incremented and decremented with relaxed order by `detail::IterationGuard` and by
  `QueryById`. **Why relaxed:** a structural change and `checkInvariants` happen on the frame thread after the pool's
  join, whose acquire–release counter orders every decrement before them. The other choice, one guard held by the phase
  runner, would leave each query's own guard counting from several threads anyway. The asserts print
  `iterationDepth()`, a new private helper returning the relaxed load.
- **Block primitives in `ecs`** (no thread in `ecs`):
  ```cpp
  namespace oly::ecs {
    // `table` indexes the query's matched tables; `firstRow` and `rowCount` are rows of that table.
    struct RowBlock {
      uint32_t table;
      uint32_t firstRow;
      uint32_t rowCount;
    };

    template <class... Ts>
    class Query {
     public:
      // Empties `blocks`, then appends blocks of at most `blockRows` rows: tables in matched order, rows in order.
      void collectBlocks(uint32_t blockRows, std::vector<RowBlock>& blocks) const;
      // The caller holds iterationGuard(); callback(Ts&...) or callback(Entity, Ts&...).
      template <class F>
      void eachIn(const RowBlock& block, F&& callback);
      // The caller holds iterationGuard(); callback(std::span<Ts>...).
      template <class F>
      void eachBlockIn(const RowBlock& block, F&& callback);
      std::span<const Entity> entitiesOf(const RowBlock& block) const;
      [[nodiscard]] detail::IterationGuard iterationGuard();
    };
  }
  ```
- **The parallel query** (`oly/app/parallel.hpp`; `app::Query` gains the two methods):
  ```cpp
  namespace oly::app {
    // Rows per block, the same on any thread count. Task 8 sets it by measurement.
    inline constexpr uint32_t ParallelBlockRows = 1024;

    struct NoOutput {};

    // Deferred like Commands, on entities that exist: there is no spawn here.
    class BlockCommands {
     public:
      template <class T>
      void add(ecs::Entity entity, T&& value);
      template <class T>
      void remove(ecs::Entity entity);
      void destroy(ecs::Entity entity);
      void addById(ecs::Entity entity, ecs::ComponentId componentId, void* value);
      void removeById(ecs::Entity entity, ecs::ComponentId componentId);
    };

    template <class Output>
    class BlockContext {
     public:
      std::span<const ecs::Entity> entities() const noexcept;
      uint32_t index() const noexcept;
      BlockCommands commands() noexcept;
      // E must be declared in the Engine (OLY_ASSERT naming emit and the type).
      template <class E>
      void emit(const E& event);
      void output(const Output& value)
        requires(!std::is_same_v<Output, NoOutput>);
    };

    // Valid until the system's next eachParallel or eachBlockParallel.
    template <class Output>
    class BlockOutputs {
     public:
      uint32_t count() const noexcept;
      // callback(const Output&), blocks in block order, each block in the order of its output calls.
      template <class F>
      void each(F&& callback) const;
    };

    template <class... Ts>
    class Query {
     public:
      // callback(BlockContext<Output>&, Ts&...) or callback(BlockContext<Output>&, ecs::Entity, Ts&...).
      template <class Output = NoOutput, class F>
      BlockOutputs<Output> eachParallel(F&& callback);
      // callback(BlockContext<Output>&, std::span<Ts>...).
      template <class Output = NoOutput, class F>
      BlockOutputs<Output> eachBlockParallel(F&& callback);
    };
  }
  ```
  - `Output` must be trivially copyable (`static_assert`, message names `eachParallel`): the outputs are stored as bytes
    in a per-system scratch the `Engine` keeps (`detail::ParallelScratch`, by `SystemId`: the block list, one
    `CommandBuffer`, one `EventStaging` and one output byte vector per block, one busy record per thread), so a warm
    step allocates nothing.
  - **The driver**, in `app::Query`: take `iterationGuard()`, `collectBlocks(ParallelBlockRows, …)`, grow the scratch,
    then run every block, through `core::parallelFor` when `RunContext::pool` is set, has more than one thread and
    there is more than one block, otherwise inline in block order. After the join, append each block's commands to
    `RunContext::commands` and each block's events to the system's staging, in block order.
  - `app::Query` keeps a `detail::RunContext*` given by `SystemParameter<Query>::fetch`. `RunContext` gains
    `core::JobPool* pool` (null in the frame schedule, which stays serial on the calling thread, spec §5.1),
    `detail::EventStaging& events`, `const detail::EventQueues& queues` (for `typeOf`), `detail::ParallelScratch& scratch`
    and `std::vector<BlockTiming>* blockTimings` (null while timing is off).
  - **The callback's contract** (`limits.md` and `queries.md`, spec §5.2): it writes only the rows of its block, through
    the references or spans it receives or a `Lookup<T>` on an entity of its block; it reads anything its system
    declared; every component and event type it names
    is registered before the first frame call (the schema registers its own; a type that is not in a schema is named
    once, e.g. `oly::ecs::componentId<T>()` in a plugin's `install`), because `componentId<T>()` registers on first use
    into a process-wide table.
- **Timing per job** (spec §5.7):
  ```cpp
  struct SystemTiming {
    SystemId system;
    std::string_view name;
    PhaseId phase;
    std::string_view phaseName;
    bool ran;
    uint64_t nanoseconds;
    uint32_t thread;
    uint64_t startNanoseconds;
    uint64_t endNanoseconds;
    uint32_t blocks;
  };

  // One per thread that took blocks of the system's parallel queries in its last run.
  struct BlockTiming {
    uint32_t thread;
    uint64_t startNanoseconds;
    uint64_t endNanoseconds;
    uint32_t blocks;
  };

  // In Engine: the records of the system's last run while timing is on; empty otherwise.
  std::span<const BlockTiming> blockTimings(SystemId system) const;
  ```
  Start and end count nanoseconds of `steady_clock` from the `setTimingEnabled(true)` call. A thread's record spans its
  first block's start to its last block's end, summed over the system's parallel queries. Each system writes only its
  own records, so systems side by side never share one.
- **C API** (spec §5.8): `olyEngineCreate(double fixedHz, uint32_t maxStepsPerFrame, uint32_t maxEventRounds,
  uint32_t threadCount)`. The TS client passes 1: `web` runs one thread (spec §2).
- **Measurement** (spec §5.9): the git-ignored `.superpowers/cpu-measure.yaml` gives the `dev` service `cpus: "8"`.
  `compare.sh` makes two `./spur dev` calls: `inside.sh build` (the two checkouts, under `ENXAME_BUILD_COMPOSE_FILE`)
  and then `inside.sh compare|single` (the runs, under `ENXAME_RUN_COMPOSE_FILE`); each variable, when set, becomes
  `COMPOSE_FILE` for its call only. The second call's `oly build --release` finds the build up to date. `ENXAME_THREADS`,
  when set, adds `--threads <n>` to commit B's runs in `compare` mode and to the runs of `single` mode; commit A never
  gets it (phase 0's binary has no such option).

## Global Constraints

- Toolchain only through `./spur` from Git Bash; no `docker compose build`; no compiler on the host.
- Every `./spur` call and every `compare.sh` call runs with `COMPOSE_FILE=docker-compose.yaml:.superpowers/cpu-limit.yaml
  COMPOSE_PATH_SEPARATOR=:` exported (4 CPUs), except the measurement runs of Task 8, which use the 8-CPU override as
  written there.
- `-Wall -Wextra -Wpedantic -Werror` on every oly target.
- No 2D-only type or rule in `core`, `ecs` or `app`; no thread in `ecs`; `engine/` never depends on `plugins/`; game
  names only in `engine/testing/fixture/` and `games/`.
- A block size never derives from the thread count; no result, id or hash depends on the thread count or on timing
  (spec §2 anti-goals). No pool task waits on I/O or on another task, except `run`'s join of its own job.
- Default `threadCount` is 1 in `EngineConfig`, the C API callers of tests, and every engine and plugin test suite.
- No `enxame.hash.*`, `enxame.save.*` or `enxame.replay_determinism` value changes (roadmap rules 6 and 7); if one does,
  stop and report.
- Every change to `table`, `archetype`, `query*`, `command_buffer` or `world` keeps `checkInvariants` covering it and
  gets the `spec-conformance-reviewer` and `perf-reviewer` agents before its commit.
- New tests follow the `add-test-case` skill: wired in `tests/CMakeLists.txt`, seen running (case count), and
  `CHECK_INVARIANTS(world)` after each structural operation in a test that builds a `World`.
- A test that guards a property is seen failing once against a mutation of the code it guards; the mutation is made and
  undone with the editing tool, never with `git checkout` or `git restore`.
- Every public API change updates `docs/` and `CHANGELOG.md` `## Unreleased` in the same commit, following
  `docs/reference/contributor/docs-style.md`.
- Format with `./spur format <files>` before each commit; `./spur format-check` passes.
- Code style: `docs/reference/contributor/code-style.md`. A comment states a reason, a measurement with its date, or a
  silent trap of a public symbol; nothing else.
- Commits in English, conventional (`feat(core): …`), ending with the attribution line the session gives.

## Review Focus

- **An exception thrown by a system or a block on a worker.** It must reach `Engine::frame`'s caller on the frame thread
  (not `std::terminate`), with no new system or block started after it, and the next `frame` must recover as it does
  today. Task 1 pins the pool half; Task 3 pins a side-by-side system that throws; Task 4 a block that throws.
- **Row counts that do not fit the block size**: a query whose tables hold 0, 1, `ParallelBlockRows - 1`,
  `ParallelBlockRows + 1` rows, several tables, and more threads than blocks. Every row is visited once and the outputs
  come in table, then row, order. Task 2 pins `collectBlocks`; Task 4 pins the outputs at 1 and 8 threads.
- **Two systems side by side that both run a parallel query**, plus a system that records `Commands` before, between
  and after its own parallel loop. The pool must not deadlock on the nested joins, and the commands must reach the
  flush in the order the serial loop gives. Task 4 pins both at 4 threads.
- **More threads than CPUs** (`--threads 16` under the 4-CPU cap, or `threadCount = 0` reporting the host's 12 CPUs in a
  container): same hashes, no hang, and workers asleep between frames. Task 6 runs the Enxame hashes at 16 threads; Task
  1 checks that a pool idle for 100 ms used under 10 ms of CPU time (`std::clock`).
- **An `Engine` destroyed right after frames, two `Engine`s in one process, and a pool destroyed with sleeping
  workers.** No hang, no leak under ASan, no race under TSan. Task 1 and Task 3 pin them.

## Measurements

Task 8 writes here: the machine, the CPU quota, the block size candidates with their S1 p50 at 8 threads, the chosen
`ParallelBlockRows`, and the row 2 result (ratio p50, its pairs range, p99, absolute p50, the 1/2/4/8 curve).

- Machine: Docker container (gcc:14) on WSL2/Windows 11; builds under the 4-CPU quota, runs under the 8-CPU quota (`.superpowers/cpu-measure.yaml`).
- Block size, S1 at 100 000 enemies, `--threads 8`, 5 runs each, `step.p50` (ns): 256 rows: 3 944 677, 4 010 412, 4 121 771, 4 353 117, 4 382 564 (median 4 121 771); 1024 rows: 4 013 139, 4 037 374, 4 061 240, 4 109 260, 4 342 942 (median 4 061 240); 4096 rows: 4 202 757, 4 251 159, 4 312 976, 4 401 112, 4 482 035 (median 4 312 976). Chosen on 2026-12-03: `ParallelBlockRows` = 1024 (lowest median; 256 is within 2 %, and the larger block wins).

---

### Task 1: The pool, and a TSan preset

**Files:**
- Create: `engine/runtime/core/include/oly/core/job_pool.hpp`, `engine/runtime/core/src/job_pool.cpp`,
  `engine/runtime/core/tests/job_pool.cpp`
- Modify: `engine/runtime/core/CMakeLists.txt` (`Threads::Threads` on non-Emscripten builds),
  `engine/runtime/core/tests/CMakeLists.txt`, `cmake/OlyOptions.cmake` (`OLY_SANITIZE_THREAD`), `CMakePresets.json`
  (`debug-tsan` configure, build and test presets), `Spurfile` (`tsan-test`), `docs/reference/contributor/commands.md`,
  `docs/explanation/architecture/build-and-tests.md`

**Interfaces:**
- Produces: `oly::core::Job`, `oly::core::JobPool`, `oly::core::parallelFor` (Decisions); the `debug-tsan` preset and
  `./spur tsan-test [ctest arguments]`, which runs `PRESET=debug-tsan spur test` with `-R '^(core|ecs|app)\.'` unless
  arguments are given.

- [ ] **Step 1: Write the failing suite `core.job_pool`**

  ```cpp
  TEST_CASE("parallelFor calls each index once") {
    oly::core::JobPool pool(4);
    std::vector<std::atomic<uint32_t>> calls(10000);

    oly::core::parallelFor(pool, 10000, [&](uint32_t index, uint32_t) {
      calls[index].fetch_add(1, std::memory_order_relaxed);
    });

    for (const std::atomic<uint32_t>& count : calls) {
      CHECK(count.load() == 1);
    }
  }
  ```
  Also, each in its own `TEST_CASE`:
  - one thread: `JobPool(1).threadCount() == 1`, and `parallelFor` over 100 indices records indices `0..99` in order,
    all with thread 0;
  - `JobPool(0).threadCount() == std::max(1u, std::thread::hardware_concurrency())`;
  - `currentThread()`: 0 on the test's thread; inside `parallelFor(pool(4), 4000, …)` every reported thread is below 4,
    and the threads that called the body report the same value as `pool.currentThread()` inside it;
  - an index that throws `std::runtime_error("block 7")` on a 4-thread pool: `CHECK_THROWS_WITH(parallelFor(...),
    "block 7")`, no index above the thrower's starts after the throw is seen (count the calls that start after a
    `std::atomic<bool> thrown` became true: 0 or the few already claimed, never all remaining), and a second
    `parallelFor` on the same pool then visits all of its indices;
  - nested: `parallelFor(pool(4), 8, …)` whose body runs `parallelFor(pool, 8, …)` adding into a `std::atomic<uint64_t>`:
    the sum is 64;
  - a `Job` whose pieces become ready one at a time (piece `i + 1` only after piece `i` finished, a chain of 50): all 50
    run, in order, on a 4-thread pool;
  - a pool idle for 100 ms after one `parallelFor`: `std::clock()` advances by less than `CLOCKS_PER_SEC / 100` over
    the sleep, then the pool is destroyed and the test returns (no hang).
- [ ] **Step 2: Register it** with `oly_add_test(MODULE core NAME job_pool SOURCES job_pool.cpp)`, run
  `./spur test -R '^core\.job_pool'`. Expected: build fails, `oly/core/job_pool.hpp` not found.
- [ ] **Step 3: Implement `JobPool`, `Job` and `parallelFor`** as the Decisions say. The workers are `std::thread`s
  started in the constructor and joined in the destructor after setting a stop flag under the mutex.
- [ ] **Step 4: Run it.** `./spur test -R '^core\.'` Expected: PASS, the case count of `core.job_pool` is 8.
- [ ] **Step 5: The TSan preset.** `OLY_SANITIZE_THREAD` ("TSan") in `OlyOptions.cmake`, applied like `OLY_SANITIZE`
  (top level only, `-fsanitize=thread -fno-omit-frame-pointer` on compile and link); both on is a `FATAL_ERROR`
  ("OLY_SANITIZE and OLY_SANITIZE_THREAD exclude each other"). `debug-tsan` inherits `base` with `CMAKE_BUILD_TYPE
  Debug`, `OLY_SANITIZE_THREAD ON`, `OLY_BUILD_TESTS ON`, `OLY_BUILD_BENCH OFF`, plus its build and test presets.
- [ ] **Step 6: Run it.** `./spur tsan-test -R '^core\.'` Expected: PASS with no `WARNING: ThreadSanitizer` in the
  output. **[hypothesis]** TSan runs in the container as is. If it stops with `FATAL: ThreadSanitizer: unexpected memory
  mapping`, the task wraps ctest in `setarch "$(uname -m)" -R` and says so in `commands.md`.
- [ ] **Step 7: Prove TSan sees a race.** Temporarily make `parallelFor`'s index counter a plain `uint32_t`, run Step
  6: expected a `ThreadSanitizer: data race` report. Undo it with the editing tool and run Step 6 again: clean.
- [ ] **Step 8: The other builds.** `./spur windows-test -R '^core\.'` and `PRESET=wasm-debug ./spur test -R '^core\.'`.
  Expected: PASS on both (on `wasm-debug`, run only `JobPool(1)` cases: the suite skips the multi-thread cases under
  `__EMSCRIPTEN__` without `__EMSCRIPTEN_PTHREADS__`, and one `contract_death` case `job_pool_needs_threads` builds a
  `JobPool(2)` there, expecting substrings `JobPool` and `needs threads`; register it only when `EMSCRIPTEN` is set).
- [ ] **Step 9: Document** the `tsan-test` task in `commands.md` and the preset in `build-and-tests.md`, then
  `./spur format` and commit: `feat(core): add a fork-join JobPool and a TSan preset`.

### Task 2: `ecs` — atomic iteration counter, row blocks and `CommandBuffer::append`

**Files:**
- Modify: `engine/runtime/ecs/include/oly/ecs/world.hpp:77,111`, `engine/runtime/ecs/src/world.cpp` (the
  `iterating_` asserts and `checkInvariants` I-11), `engine/runtime/ecs/src/snapshot.cpp:71,113`,
  `engine/runtime/ecs/include/oly/ecs/detail/query_cache.hpp` (`QueryCacheBase`, `IterationGuard`),
  `engine/runtime/ecs/include/oly/ecs/query.hpp`, `engine/runtime/ecs/include/oly/ecs/query_by_id.hpp:131,201`,
  `engine/runtime/ecs/include/oly/ecs/command_buffer.hpp`, `engine/runtime/ecs/src/command_buffer.cpp`,
  `docs/superpowers/specs/2026-10-16-ecs-archetype-spec.md` (I-11 row),
  `docs/explanation/architecture/ecs.md:49`, `docs/reference/cpp/queries.md`
- Test: `engine/runtime/ecs/tests/queries.cpp`, `engine/runtime/ecs/tests/command_buffer.cpp`

**Interfaces:**
- Produces: `ecs::RowBlock`, `Query::collectBlocks`, `Query::eachIn`, `Query::eachBlockIn`, `Query::entitiesOf`,
  `Query::iterationGuard` (Decisions); `void CommandBuffer::append(CommandBuffer& source)`.

- [ ] **Step 1: Write the failing cases.** In `queries.cpp`:
  ```cpp
  TEST_CASE("collectBlocks cuts each table into blocks of at most blockRows rows, in table then row order") {
    oly::ecs::World world;
    for (uint64_t index = 0; index < 5; ++index) {
      world.spawn(A{index});
      CHECK_INVARIANTS(world);
    }
    for (uint64_t index = 0; index < 3; ++index) {
      world.spawn(A{100 + index}, B{index, 2 * index});
      CHECK_INVARIANTS(world);
    }
    auto& query = world.query<A>();
    std::vector<oly::ecs::RowBlock> blocks;

    query.collectBlocks(2, blocks);

    CHECK(blocks.size() == 5);
    CHECK(blocks[0].firstRow == 0);
    CHECK(blocks[2].rowCount == 1);
    CHECK(blocks[3].table != blocks[2].table);
    CHECK(blocks[4].rowCount == 1);
  }
  ```
  (The `{A}` table holds 5 rows: blocks of 2, 2 and 1; the `{A, B}` table 3 rows: 2 and 1.) Also:
  - `eachIn` over every block of that list, under one `iterationGuard()`, visits the 8 values of `A` once each, in the
    order `each` gives, and `entitiesOf(block)` equals the entities `each` passes for those rows;
  - `eachBlockIn` hands spans of `rowCount` elements starting at `firstRow`;
  - an empty table (spawn then destroy its only entity) gives no block, and `collectBlocks` empties a non-empty vector
    first;
  - while an `iterationGuard()` lives, `world.isIterating()` is true; after it, false, and `CHECK_INVARIANTS` passes.
  In `command_buffer.cpp`:
  - `append` keeps recording order: buffer X records `add(e1, A{1})`, `destroy(e2)`; buffer Y records `add(e1, A{2})`,
    `remove<B>(e3)`; `X.append(Y)`, flush X: `e1` holds `A{2}`, `e2` is dead, `e3` lost `B`; `Y.empty()`;
    `CHECK_INVARIANTS` after the flush;
  - with `LifeCounter`: two buffers each `add` one `LifeCounter`, append, flush, destroy the `World` in a block:
    `LifeCounter::alive == 0` after it;
  - a spawn in Y, appended into X and flushed through X, is alive with its components; a spawn in Y appended and never
    flushed is released when X is destroyed (`world.isAlive` false, and the slot is reused by the next spawn).
  - A death case `append_other_world` in `ecs/tests/contract_death.cpp` and in `CASES`: two `World`s, expecting
    substrings `append` and `different Worlds`.
- [ ] **Step 2: Run them.** `./spur test -R '^ecs\.(queries|command_buffer|contract_death)'` Expected: build fails on the
  missing members.
- [ ] **Step 3: Implement** the atomic counter, `iterationDepth()`, the block primitives (`collectBlocks` walks
  `matched_` and skips empty tables; `eachIn` and `eachBlockIn` reuse `callRows` and `callBlock` with an offset and a
  count), and `append` as the Decisions say. Update the I-11 row of the ECS spec to: "Outside `each`, `eachBlock`, a
  parallel query and an observer, `iterating_ == 0`; several queries may hold it at once, from several threads, so it is
  atomic". Update `ecs.md:49` and add the block primitives to `queries.md` (marked as engine-level: a game calls
  `eachParallel`).
- [ ] **Step 4: Run them.** `./spur test -R '^ecs\.'`, then `./spur tsan-test -R '^ecs\.'`. Expected: PASS, the new
  cases counted.
- [ ] **Step 5: Prove `append`'s order test.** Temporarily make `append` prepend `source`'s records (record them before
  the existing ones) and run the order case: expected FAIL on `A{2}`. Undo with the editing tool; PASS.
- [ ] **Step 6: Review.** Run the `spec-conformance-reviewer` and `perf-reviewer` agents on the diff. Expected from
  `perf-reviewer`: `each` and `eachBlock` compile to the same inner loop as before (the guard is one relaxed atomic add
  per call, outside the row loop). Fix what they confirm.
- [ ] **Step 7: Commit** (`CHANGELOG.md`: `CommandBuffer::append`, the block primitives): `feat(ecs): make the
  iteration counter atomic, cut queries into row blocks and append command buffers`.

### Task 3: Systems side by side

**Files:**
- Create: `engine/runtime/app/src/phase_job.hpp`, `engine/runtime/app/tests/parallel_schedule.cpp`
- Modify: `engine/runtime/app/include/oly/app/engine.hpp` (`EngineConfig`, members, `threadCount()`),
  `engine/runtime/app/src/engine.cpp` (`closeRegistration`, `runSystems`, `recoverFromInterruptedFrame`),
  `engine/runtime/app/include/oly/app/access.hpp` (`allocates`), `engine/runtime/app/include/oly/app/system_parameters.hpp`
  (`Commands`, `Tasks`, `Events`, `RunContext`, the comment at line 207),
  `engine/runtime/app/include/oly/app/detail/event_queues.hpp`, `engine/runtime/app/src/event_queues.cpp`,
  `engine/runtime/app/include/oly/app/detail/schedule_graph.hpp`, `engine/runtime/app/src/schedule_graph.cpp`,
  `engine/runtime/app/CMakeLists.txt` if `app` needs `oly::core` linked explicitly,
  `engine/runtime/app/tests/CMakeLists.txt`, `docs/reference/cpp/engine-and-systems.md`,
  `docs/explanation/architecture/app.md`
- Test: `engine/runtime/app/tests/parallel_schedule.cpp`, `engine/runtime/app/tests/system_order.cpp`
  (`predecessorSlots`)

**Interfaces:**
- Consumes: `core::JobPool`, `core::Job` (Task 1); `ecs::CommandBuffer::append` (Task 2).
- Produces: `EngineConfig::threadCount`, `Engine::threadCount()`, `Access::allocates`,
  `SchedulePlan::predecessorSlots`, `detail::EventStaging`, `EventQueues::append`, `RunContext` with `pool`, `events`,
  `queues` (const), `scratch` and `blockTimings` (Task 4 fills `scratch` and `blockTimings`; this task passes a
  per-system `detail::ParallelScratch` that is still an empty struct and `nullptr`).

- [ ] **Step 1: Write the failing suite `app.parallel_schedule`.** Helpers in the file: `runSteps(Engine&, int steps)`
  calls `frame(0)` then `frame(step / 60.0)` for each step. Cases (each `TEST_CASE` builds its `World` and `Engine`, and
  each case that compares thread counts runs the same body for `threadCount` 1, 2 and 8):
  - **Side by side.** Two systems in `Update` with no conflict and no constraint, each spinning until an
    `std::atomic<int> arrived` shared through a resource of its own reaches 2 (bounded: give up after 2 s and record a
    failure); with 4 threads both arrive. With 1 thread, run the same pair without the wait and check they ran in
    dispatch order (a resource vector records names: `{"a", "b"}`).
  - **Constraints hold.** Ten systems `s0`..`s9`, `s(i)` after `s(i-1)` for even `i`. Each takes a ticket on entry and
    one on exit from a `mutable std::atomic<uint32_t>` in a `Res<const Tickets>` (a test device: the atomic is the only
    shared write) and stores both in a resource of its own, `Stamp<I>`: for every constraint pair, the first's exit
    ticket is below the second's entry ticket, on 8 threads, over 100 steps. The side-by-side case shares its
    `arrived` counter the same way.
  - **Spawn order across thread counts.** Systems `spawnA` and `spawnB` (`Commands`, each spawns 3 entities with
    `A{step * 10 + k}` and stores their ids in a resource), plus four non-conflicting reader systems; after 20 steps
    the stored ids and `worldHash` (a local fold of index, generation and `A`) are equal on 1, 2 and 8 threads.
  - **Commands and events reach the flush in dispatch order.** Two systems side by side that emit `Events<Ping>` with
    values of their own, and one `Commands` system between them in dispatch order that adds `A` values: the order of
    `Ping` values in the handler's batch and the final `A` values equal the 1-thread run on 8 threads.
  - **A runs-alone system is alone.** A `Commands` system `alone` and three others in the same phase, each raising an
    `std::atomic<int> running` on entry and lowering it on exit; `alone` records the maximum it saw: 1, on 8 threads.
  - **An exception on a worker.** Two side-by-side systems; one throws `std::runtime_error("system failed")` on step 3:
    `CHECK_THROWS_WITH(engine.frame(...), "system failed")`; then the next two `frame` calls recover and the next one runs
    both systems again; `CHECK_INVARIANTS(world)`.
  - **Two Engines, destroyed right after frames.** Two `World`/`Engine` pairs at 4 threads each, 10 steps each,
    interleaved, then destroyed in creation order: the test returns.
  - **The frame schedule stays on the calling thread.** A `Render` system records `std::this_thread::get_id()`: equal
    to the test's thread on 8 threads.
  In `system_order.cpp`: `buildSchedule` over `a → b`, `a → c` in one phase gives `predecessorSlots[phase]` of
  `{{}, {0}, {0}}` for dispatch order `a, b, c`.
- [ ] **Step 2: Register and run.** `oly_add_test(MODULE app NAME parallel_schedule SOURCES parallel_schedule.cpp
  SUPPORT engine/runtime/ecs/tests/support)`; `./spur test -R '^app\.(parallel_schedule|system_order)'`. Expected:
  build fails on `threadCount`.
- [ ] **Step 3: Implement** as the Decisions say: `EngineConfig::threadCount`, the pool member, `Access::allocates`,
  `predecessorSlots`, the segments computed in `closeRegistration`, `PhaseJob`, the per-system buffers, the append in
  dispatch order, and the reset of every per-system buffer in `recoverFromInterruptedFrame`. Replace the comment at
  `system_parameters.hpp:207` with the true contract: liveness reads declare nothing because a system with `Commands`
  runs alone, so no `spawn` grows the entity store while another system reads it.
- [ ] **Step 4: Run.** `./spur test -R '^app\.'`, then `./spur tsan-test -R '^app\.'`. Expected: PASS, no TSan report;
  every existing `app` suite still passes on the default of 1 thread.
- [ ] **Step 5: Prove the alone rule's test.** Temporarily treat `allocates` as false in the segment builder; run the
  "alone" case: expected FAIL (maximum above 1). Undo with the editing tool; PASS.
- [ ] **Step 6: Document** `EngineConfig::threadCount`, `Engine::threadCount`, who runs side by side and who runs alone
  in `engine-and-systems.md` ("Access conflicts" and a new "Threads" section) and the dispatch in `app.md`;
  `CHANGELOG.md`. Format and commit: `feat(app): run the systems of a phase side by side on the Engine's pool`.

### Task 4: Parallel queries

**Files:**
- Create: `engine/runtime/app/include/oly/app/parallel.hpp`, `engine/runtime/app/tests/parallel_query.cpp`,
  `engine/runtime/app/tests/negative/block_commands_spawn.cpp`
- Modify: `engine/runtime/app/include/oly/app/system_parameters.hpp` (`Query`, `SystemParameter<Query>::fetch`,
  `detail::ParallelScratch`), `engine/runtime/app/src/engine.cpp`, `engine/runtime/app/tests/CMakeLists.txt`,
  `engine/runtime/app/tests/contract_death.cpp`, `docs/reference/cpp/queries.md`, `docs/reference/limits.md`

**Interfaces:**
- Consumes: `RowBlock` primitives and `iterationGuard` (Task 2); `RunContext` (Task 3); `core::parallelFor` (Task 1).
- Produces: `ParallelBlockRows`, `NoOutput`, `BlockCommands`, `BlockContext<Output>`, `BlockOutputs<Output>`,
  `Query::eachParallel`, `Query::eachBlockParallel` (Decisions).

- [ ] **Step 1: Write the failing suite `app.parallel_query`.** Each case runs its body on 1 and on 8 threads and compares:
  ```cpp
  struct Respawn {
    Position* position;
  };

  void moveAll(Query<Position> positions, Res<Draws> draws) {
    BlockOutputs<Respawn> respawns = positions.eachParallel<Respawn>([](BlockContext<Respawn>& block, Position& position) {
      if (position.x > 100.0f) {
        block.output(Respawn{&position});

        return;
      }

      position.x += 1.0f;
    });

    respawns.each([&](const Respawn& respawn) {
      respawn.position->x = static_cast<float>(draws->next++);
    });
  }
  ```
  - With `ParallelBlockRows * 3 + 7` entities split over two tables (half also hold `B`), `x` starting at
    `index % 120`, after 50 steps every `x` and the `Draws::next` value equal the 1-thread run (the draw order is block
    order on any thread count).
  - Row counts: tables of 0, 1, `ParallelBlockRows - 1` and `ParallelBlockRows + 1` rows: every row visited once
    (`eachParallel` increments a per-row counter), `BlockContext::index()` runs `0..n-1`, and each block's
    `entities()` has `rowCount` entities.
  - `eachBlockParallel` hands spans whose sizes sum to the row count and never exceed `ParallelBlockRows`.
  - Block commands: blocks `destroy` the entities with odd `A` and `add` a registered tag `Marked` to the others; after
    the flush the survivors and their tags equal the 1-thread run; `CHECK_INVARIANTS(world)`.
  - A system with `Commands` records `add(first, A{1})`, then runs a parallel loop whose blocks `add(row entity, A{2})`,
    then records `add(first, A{3})`: after the flush `first` holds `A{3}`, and the others `A{2}` (serial order).
  - Two side-by-side systems on 4 threads, each with a parallel query over its own component, each emitting
    `Ping{block index}` from its blocks: the handler's batch is system `a`'s pings in block order, then `b`'s.
  - A block that throws on block 5: `frame` rethrows, `world.isIterating()` is false, `CHECK_INVARIANTS(world)` passes,
    and the next frames recover.
  - A parallel query in a `Render` system runs its blocks on the calling thread (`std::this_thread::get_id()` recorded
    per block, all equal to the test's thread on 8 threads).
  - A warm step allocates nothing: a copy of `moveAll` reads `allocationCount()` (`alloc_counter.hpp`) on entry and on
    exit and stores the difference in a resource; at step 10, on 1 and on 8 threads, it is 0.
- [ ] **Step 2: The negative case and the death case.** `negative/block_commands_spawn.cpp` calls
  `block.commands().spawn()`; register `oly_add_negative_compile(block_commands_spawn "has no member named 'spawn'")`.
  Death case `block_emit_undeclared` (a block emits an undeclared event; substrings `emit` and the event's type name)
  in `contract_death.cpp` and in `CASES`.
- [ ] **Step 3: Run.** `oly_add_test(MODULE app NAME parallel_query SOURCES parallel_query.cpp
  ../../ecs/tests/support/alloc_counter.cpp SUPPORT engine/runtime/ecs/tests/support)`;
  `./spur test -R '^app\.(parallel_query|negative_compile|contract_death)'`.
  Expected: build fails on `parallel.hpp`.
- [ ] **Step 4: Implement** the driver, `BlockContext`, `BlockCommands`, `BlockOutputs` and the scratch as the Decisions
  say. `ParallelBlockRows` carries the comment `// Initial value, not measured; Task 8 of the phase 3a plan measures it.`
  until Task 8 replaces it.
- [ ] **Step 5: Run.** `./spur test -R '^app\.'` then `./spur tsan-test -R '^app\.'`. Expected: PASS, no TSan report.
- [ ] **Step 6: Prove the order test.** Temporarily append the block buffers in reverse block order; run the outputs
  and pings cases: expected FAIL. Undo with the editing tool; PASS.
- [ ] **Step 7: Document** `eachParallel`, `eachBlockParallel`, `BlockContext`, `BlockOutputs` in `queries.md`, with the
  callback's contract; in `limits.md`, the contract (a write outside the block is a data race the engine cannot see) and
  the registration rule for types named in a callback. `CHANGELOG.md`. Format and commit: `feat(app): split a query's
  rows across the pool with eachParallel`.

### Task 5: Timing per job

**Files:**
- Modify: `engine/runtime/app/include/oly/app/timing.hpp`, `engine/runtime/app/include/oly/app/engine.hpp`
  (`blockTimings`), `engine/runtime/app/src/engine.cpp` (`rebuildTimingSlots`, the system runner),
  `engine/runtime/app/include/oly/app/parallel.hpp` (record per thread), `engine/runtime/app/tests/timing.cpp`,
  `docs/reference/cpp/engine-and-systems.md` ("Time per system")

**Interfaces:**
- Consumes: the driver (Task 4).
- Produces: `SystemTiming` with `thread`, `startNanoseconds`, `endNanoseconds`, `blocks`; `BlockTiming`;
  `Engine::blockTimings(SystemId)` (Decisions).

- [ ] **Step 1: Write the failing cases** in `timing.cpp`: on 4 threads, timing on, a system with a parallel query over
  `ParallelBlockRows * 8` rows: after a step, its `SystemTiming` has `ran`, `blocks == 8`,
  `startNanoseconds <= endNanoseconds` and `nanoseconds == endNanoseconds - startNanoseconds`; `blockTimings(system)`
  sums to 8 blocks, every record has
  `thread < 4` and `startNanoseconds <= endNanoseconds`, and no two records share a thread. A system with no parallel
  query: `blocks == 0` and empty `blockTimings`. Timing off: `blockTimings` empty.
- [ ] **Step 2: Run.** `./spur test -R '^app\.timing'` Expected: build fails on the new fields.
- [ ] **Step 3: Implement.** The clock origin is taken in `setTimingEnabled(true)`.
- [ ] **Step 4: Run.** `./spur test -R '^app\.'`, `./spur tsan-test -R '^app\.timing'`. Expected: PASS.
- [ ] **Step 5: Document and commit** (`CHANGELOG.md`): `feat(app): record the thread, the span and the blocks of each
  system's run`.

### Task 6: The Enxame on the pool

**Files:**
- Modify: `games/enxame/native/horde.cpp` (`moveHorde`), `games/enxame/native/systems.hpp`,
  `games/enxame/native/command_line.hpp`, `games/enxame/native/command_line.cpp` (`--threads`),
  `games/enxame/native/headless.cpp` (`Instance`, the JSON), `games/enxame/cmake/game.cmake`,
  `games/enxame/tests/check_run.cmake`, `engine/environments/native/host/include/oly/native_host/game.hpp:19`,
  `docs/reference/native-host.md`, `docs/reference/benchmarks/enxame/README.md` ("Method": the `--threads` option)
- Create: `games/enxame/tests/check_waves.cmake`

**Interfaces:**
- Consumes: `eachParallel` and `BlockOutputs` (Task 4); `SystemTiming`, `blockTimings` (Task 5);
  `EngineConfig::threadCount` (Task 3).
- Produces: `--threads <n>` on the headless runner; JSON `systems[i].blocks` (median of the system's blocks per step) and
  `systems[i].busy` (per thread index, the median busy nanoseconds of the steps where that thread took blocks, 0 when
  never); the tests `enxame.hash.<scenario>_threads<n>`, `enxame.waves.S8_threads<n>`.

- [ ] **Step 1: Record S8's waves at the base.** In a worktree of the commit before this plan's first commit
  (`git worktree add --detach games/enxame/build/compare/s8-base <that commit>`), build and run
  `--headless --scenario S8 --size 2000 --steps 120 --commit test --out <file>` through `./spur dev` as `inside.sh`'s
  `build` and `run` do, and copy `archetypes`, `liveEntities` and `columnBytes` of the last entry of `measures.waves`.
  Then remove it: `git worktree remove --force games/enxame/build/compare/s8-base` and check `git worktree list` shows
  only the main checkout.
- [ ] **Step 2: Write the failing tests** in `game.cmake`. `enxame_check_hash` takes a test name first:
  `enxame_check_hash(<name> <scenario> <hash> <arguments...>)`, test `enxame.hash.<name>`. Every existing call passes
  `--threads 1` and keeps its name and hash; for each of S1, S2, S3 and S6 add `<scenario>_threads8` with `--threads 8`
  and `<scenario>_threads16` with `--threads 16`, same hash. `check_waves.cmake` requires exit 0 and that the last
  `measures.waves` entry has the three values of Step 1; add `enxame.waves.S8_threads1` and `enxame.waves.S8_threads8`.
  `enxame_expect_exit(bad_threads 64 "--threads must be" --headless --scenario S1 --size 1000 --threads x --commit test
  --out @OUT@)`. `check_run.cmake`, timing on: `systems[0].blocks` exists.
- [ ] **Step 3: Run.** `./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'`
  Expected: the new tests fail (`--threads` is unknown).
- [ ] **Step 4: Implement.** `moveHorde` runs `enemies.eachParallel<Respawn>` with `struct Respawn { Position*
  position; };` (a block outputs the enemy that reached the base and returns), then draws `randomBorderTile` for each
  output in block order and writes its position: **[inference, spec §5.2]** the same draws in the same order as today,
  since nothing in the loop reads a respawned position (the spatial hash was built before). `--threads` sets
  `EngineConfig::threadCount` of every `Instance` (0 when absent). The native host's `Game` defaults to
  `EngineConfig{.threadCount = 0}`.
- [ ] **Step 5: Run.** The Enxame command of Step 3, then `./spur native-games-test`. Expected: PASS, every hash as
  recorded, including `_threads16` under the 4-CPU cap.
- [ ] **Step 6: Prove the hash tests see the order.** Temporarily draw the respawns in reverse output order; run
  `-R 'enxame\.hash\.S1'` in the Enxame command: expected FAIL on S1 at 1 and 8 threads. Undo with the editing tool;
  PASS.
- [ ] **Step 7: Document** `--threads` and the new JSON fields on the benchmark page's "Method", the `Game` default in
  `native-host.md`, and `CHANGELOG.md` (the native host default). Format and commit: `feat(enxame): move the horde on a
  parallel query and take --threads`.

### Task 7: The thread count in the C API

**Files:**
- Modify: `engine/runtime/capi/include/oly/capi/c_api.h`, `engine/runtime/capi/src/engine_api.cpp:162`, every other
  caller of `olyEngineCreate` (`grep -rn 'olyEngineCreate' engine games templates --include=*.c --include=*.cpp
  --include=*.h --include=*.ts` gave 21 lines on 2026-12-03, `build/` and `dist/` excluded),
  `engine/environments/web/clients/typescript/core/src/bridge.ts`, `module.ts`, `runtime.ts`, `engine.ts` (whichever
  declares or calls the C function: read them first), `docs/reference/c-api.md:221-224`

**Interfaces:**
- Produces: `OlyEngine* olyEngineCreate(double fixedHz, uint32_t maxStepsPerFrame, uint32_t maxEventRounds, uint32_t
  threadCount)`.

- [ ] **Step 1: Write the failing case** in the `capi` suite that drives an engine (find it with `grep -ln
  'olyEngineCreate' engine/runtime/capi/tests`): `olyEngineCreate(60.0, 5, 16, 4)` runs 10 frames of the test schema with
  the same result as `olyEngineCreate(60.0, 5, 16, 1)` (compare the values the existing case reads after its frames).
- [ ] **Step 2: Run.** `./spur test -R '^capi\.'` Expected: build fails (too many arguments).
- [ ] **Step 3: Implement**; every existing C and C++ caller passes 1; the TS client passes 1 and its `EngineConfig`
  gains nothing.
- [ ] **Step 4: Run.** `./spur test -R '^capi\.'`, `./spur games-test`. Expected: PASS.
- [ ] **Step 5: Document** the parameter in `c-api.md` (0 is the machine's threads on `native`; a `web` build without
  threads accepts only 0 and 1, and 0 means 1 there), `CHANGELOG.md` under Breaking. Commit: `feat(capi): take the
  thread count in olyEngineCreate`.

### Task 8: Block size, row 2 and the phase's close

**Files:**
- Create: `.superpowers/cpu-measure.yaml` (git-ignored: `.gitignore:2`)
- Modify: `games/enxame/compare/compare.sh`, `games/enxame/compare/inside.sh`, `engine/runtime/app/include/oly/app/parallel.hpp`
  (`ParallelBlockRows`), `docs/reference/benchmarks/enxame/README.md` (a "Phase 3" section), the `.json` summaries in
  that folder, `docs/reference/limits.md`, `docs/explanation/architecture/decisions.md`, `CLAUDE.md:3`, `CHANGELOG.md`,
  this plan's "Measurements"

**Interfaces:**
- Consumes: everything above.

- [ ] **Step 1: The measurement override.** `.superpowers/cpu-measure.yaml` holds the same services as
  `.superpowers/cpu-limit.yaml`, with `dev` at `cpus: "8"`. Check: `git check-ignore -v .superpowers/cpu-measure.yaml`
  prints the `.gitignore` rule.
- [ ] **Step 2: `compare.sh` and `inside.sh`.** Add `inside.sh build <dir>...` (builds each checkout, nothing else) and
  the two compose variables and `ENXAME_THREADS` as the Decisions say. Check with a short run:
  `ENXAME_REPETITIONS=1 ENXAME_STEPS=5 ENXAME_THREADS=2 ENXAME_BUILD_COMPOSE_FILE=docker-compose.yaml:.superpowers/cpu-limit.yaml
  ENXAME_RUN_COMPOSE_FILE=docker-compose.yaml:.superpowers/cpu-measure.yaml COMPOSE_PATH_SEPARATOR=: sh
  games/enxame/compare/compare.sh --single HEAD S1`. Expected: `results:` printed, and the second container call's
  output has no `Building CXX object` line (the build of the first call is reused). Commit the scripts:
  `build(enxame): build and run a comparison under separate CPU quotas, and pass a thread count to B`.
- [ ] **Step 3: Pick `ParallelBlockRows`.** For 256, 1024 and 4096 (391, 98 and 25 blocks at 100 000 rows): set the
  constant, build the Enxame in the checkout under the 4-CPU override (`./spur dev sh -c 'cd games/enxame &&
  OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly build --release'`), then, with
  `COMPOSE_FILE=docker-compose.yaml:.superpowers/cpu-measure.yaml`, run 5 times in one `./spur dev sh -c '…'`
  `/app/games/enxame/build/cmake-release-docker/games/enxame --headless --scenario S1 --size 100000 --threads 8 --commit
  test --out /app/games/enxame/build/blocks/<size>-<n>.json` (a git-ignored folder the container can write) and take
  the median of `step.p50`. Keep the size with the lowest median;
  when two are within 2 %, keep the larger (fewer blocks, fewer timing records). Write the three medians and the date
  on the constant's comment and in "Measurements"; run `./spur test -R '^app\.'` (the tests are written against the
  constant, not a number) and commit: `perf(app): set the parallel block size by measurement on S1`.
- [ ] **Step 4: Row 2.** With the commit of Step 3 as B:
  `ENXAME_THREADS=8 ENXAME_BUILD_COMPOSE_FILE=… ENXAME_RUN_COMPOSE_FILE=… COMPOSE_PATH_SEPARATOR=: sh
  games/enxame/compare/compare.sh 5eec212 HEAD` (the two files as in Step 2). Expected: in the summary, S1 at 100000
  has ratio p50 ≤ 0.35. If it is above, stop: write the numbers in "Measurements" and report; do not tune anything
  else.
- [ ] **Step 5: The rest of the record.** The same command with `ENXAME_THREADS=1` (the other ratios on one thread), and
  `compare.sh --single HEAD S1` with `ENXAME_THREADS` at 1, 2, 4 and 8 (the curve). Copy the summaries into
  `docs/reference/benchmarks/enxame/` as `5eec212-<b7>-threads<n>-<scenario>-<size>.json` and
  `<b7>-single-threads<n>-S1-<size>.json`.
- [ ] **Step 6: The "Phase 3" section** of the benchmark page, in the shape of "Phase 1": the commands, the machine and
  the quota, a table of ratio p50, pairs range, ratio p99 and absolute p50 per scenario at 8 and at 1 thread, the S1
  curve at 100 000, and the gate line ("row 2: p50 ratio X ≤ 0.35"). It says that the gate is on p50, not p99, citing
  the spec's §3, and that p99 and absolute p50 are recorded, not gated.
- [ ] **Step 7: Close the docs.** `limits.md`: "threads (phase 3)" leaves the "Not yet" list; add "Threads on `web`" (the
  web build runs the same scheduler on one thread; a pthreads build with COOP/COEP is not done) and keep the filter line.
  `decisions.md`: two rows, "A pool without work stealing: one atomic counter per parallel query and a ready queue per
  phase" (reason: the measured work is one large uniform loop; cost: many small uneven tasks would contend; revisit
  when per-job timing shows idle workers behind a contended counter, or when phase 6 brings render tasks) and "A system
  that spawns runs alone, at its dispatch position" (reason: entity ids equal on any thread count with no new
  constraint; cost: such a system never overlaps another). `CLAUDE.md:3`: "on top of a single-threaded archetype ECS"
  becomes "on top of an archetype ECS whose systems run on a thread pool". `CHANGELOG.md`.
- [ ] **Step 8: The whole verification**, each expected to PASS: `./spur test`, `./spur tsan-test`,
  `PRESET=release ./spur test`, the Enxame command of Task 6, `./spur native-games-test`, `./spur windows-test`,
  `./spur games-test`, `./spur consumer-test`, `./spur format-check`. Commit: `docs(phase3): record row 2 and close plan
  3a`.
