# Jobs

[Docs](../../README.md#explanation) · [Oly architecture](README.md)

Code in `engine/runtime/core/include/oly/core/job_pool.hpp`, `engine/runtime/app/include/oly/app/parallel.hpp`, `engine/runtime/app/src/phase_job.hpp` and the dispatch in `engine/runtime/app/src/engine.cpp`. Spec: `docs/superpowers/specs/2026-12-03-phase3-jobs-determinism-design.md`; plan 3a, `docs/superpowers/plans/2026-12-03-phase3a-jobs.md`. Why systems declare their access and how a game sees the result: [Parallel systems](../parallel-systems.md). The rules of a parallel callback: [Parallel systems](../../reference/contract/parallel.md).

The engine runs the work of one phase on several threads in two ways: systems with no conflict and no order between them run side by side, and one system can split a query's rows across threads. Both are fork–join inside the phase, on one pool, and neither changes the result: the same input gives the same `World` on 1 thread or on N.

## The pool

`core::JobPool` (in `core`, so it knows nothing of systems) owns `threadCount − 1` worker threads; the thread that calls `run` is the remaining one and always takes part. The `Engine` creates its pool from `EngineConfig::threadCount` (1 by default: no worker, every piece inline; 0: the machine's cores) and joins it in its destructor.

Work is a `core::Job`: `tryRunOne(thread)` runs one piece or says none is ready, `done()` says every started piece finished, and `cancel()` stops handing out pieces. `run(job)` publishes the job, wakes the workers, and works on it from the calling thread until it is done. A worker spins over the published jobs instead of sleeping between pieces, because a job's ready queue can release a piece without telling the pool. Workers sleep on a condition variable between phases.

The first exception a piece throws cancels the job, and `run` rethrows it on the calling thread once the started pieces finish, so a throwing system reaches the caller of `frame` as in a serial run.

A web build has no threads: there `threadCount` 0 resolves to 1, and a count above 1 is an `OLY_ASSERT`.

## Systems side by side

When registration closes, `buildSegments` cuts each phase's dispatch order into segments. A system that **runs alone** (its access declares `allocates`, from `Commands` or `Tasks`, or `exclusive`, from `World&` or a script system) is a segment of its own and runs on the calling thread. The systems between two of them form one segment.

A segment of several systems runs as one `PhaseJob`: a ready queue over the segment's slice of the constraint graph (`SchedulePlan::predecessorSlots`). A system is ready when every system with a constraint edge to it in the segment has finished; a free thread takes the ready system with the smallest dispatch index. The dispatch order is a topological order of the same graph, so on one thread that rule reproduces the dispatch order exactly. Two systems of a segment that the graph leaves unordered are, by the conflict check, systems that do not conflict, or that no step runs both because of their states.

The pool has one outside caller at a time: the frame thread, or the simulation thread when `EngineConfig::pipelined` is on, because only the fixed steps and the rebuild use it. The frame schedule (`Render` and every other frame phase) never uses the pool: its systems call SDL, the GPU and Dear ImGui. A parallel query in a frame phase runs its blocks on the calling thread, in block order.

## Parallel queries

A system parameter `Query` offers `eachParallel` and `eachBlockParallel`. `detail::runBlocks`:

1. takes the iteration guard and asks the query for its blocks (`collectBlocks`): `ParallelBlockRows` (1024) rows at most, one table per block, tables in matched order and rows in order;
2. gives each block its own command buffer, event staging and output bytes, reused from the system's `ParallelScratch` so a warm step allocates nothing, and records there, in `written`, the components the query iterates mutably, which the asserts of `Lookup` and `Query` read while the blocks run;
3. runs the blocks through `core::parallelFor`, a job whose pieces are handed out by one atomic counter, or inline in block order when the pool has one thread or there is one block;
4. after the join, appends each block's commands and events to the system's buffers in block order, and returns the outputs as `BlockOutputs`, read in block order.

A block's `BlockContext` offers `BlockCommands` (add, remove and destroy on entities that exist), `emit`, and `output`. It offers no `spawn`, because reserving an index writes the entity store. A parallel loop nested inside a block of the same system is an `OLY_ASSERT`.

`ParallelBlockRows` is a constant, never derived from the thread count, so the list of blocks and their order do not depend on the pool. It was set by measurement on 2026-12-03: 256, 1024 and 4096 rows gave a median step p50 of 4.12, 4.06 and 4.31 ms on the roadmap's horde scenario at 100 000 entities and 8 threads, and the larger block of the two closest means fewer blocks and fewer timing records.

## Why the result does not depend on the thread count

- **Per-system buffers, appended in dispatch order.** Each system records its commands into its own `CommandBuffer` and its events into its own `EventStaging`. `appendPhaseOutput` appends them to the phase's in dispatch order before the one flush, so the flush sees what one thread would have recorded.
- **Blocks in block order.** A parallel query appends its blocks' commands and events, and exposes their outputs, in block order, and the block order is fixed by the constant block size.
- **Serial allocation.** Entity ids and task handles are reserved at the call. Only a system that runs alone can reserve them, at its dispatch position, and a block cannot spawn, so ids and handles come out in the same order on any thread count. Running alone, and not only apart from other spawners, is needed because a spawn may grow the entity store while a system beside it reads it through `Lookup` or `isAlive`.
- **An atomic iteration counter.** The `World`'s `iterating_` counter is atomic (relaxed), because several queries iterate at once; the calling thread reads it only after the join ([ecs.md](ecs.md#iteration-and-structural-changes)).

## Timing

With `Engine::setTimingEnabled(true)`, each system run records its thread, start, end and block count (`SystemTiming`), and a system with a parallel query records, per thread, the span of the blocks it took and how many (`BlockTiming`, through `Engine::blockTimings`). The records carry start and end times, not only durations, so a timeline can be drawn from them. The [profiler plugin](../../reference/plugins/profiler.md) keeps the last frames of these records and writes them as a Perfetto trace.

## Checks

- `./spur tsan-test` builds the `debug-tsan` preset (ThreadSanitizer, `OLY_SANITIZE_THREAD`) and runs the `core`, `ecs`, `app` and `assets` suites under it, including the pool and the parallel query suites ([Build, tests and tools](build-and-tests.md#presets)).
- `app.parallel_schedule` and `app.parallel_query` check, among other cases, that entity ids, the order of commands and events, and the outputs of blocks are the same on any thread count.

## What is not built

- **Work stealing.** One counter per parallel query and one ready queue per segment fit the measured work, one large uniform loop. The decision is to revisit per-worker deques when per-job timing shows workers idle behind a contended counter or queue, or when render work brings many small uneven tasks ([decisions.md](decisions.md#jobs)).
- **Threads on `web`**, which need an Emscripten pthreads build and a page served with the COOP and COEP headers.
