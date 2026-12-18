# physics2d contact detection

[Reference](../../../README.md#reference) · Related: [Benchmark results](../README.md)

The cost of `physics2d.detectContacts` in one fixed step, against testing every pair. There is no pass target: the numbers are the baseline of later changes.

## Method

- Commit measured: `dd50231`, the commit before the benchmark was added (`PRESET=release ./spur build`).
- Command: `./spur dev ./build/release/bench/physics2d_bench_contacts --benchmark_repetitions=5 --benchmark_report_aggregates_only=true --benchmark_out=docs/reference/benchmarks/physics2d/contacts.json`. The file holds the mean, median, standard deviation and coefficient of variation of each benchmark; the tables below use the median.
- Machine: Docker container on WSL2/Windows 11, 12 CPUs at ~3.6 GHz. Threads: 1 and 8 (`EngineConfig::threadCount`).
- Scene: N circles of radius 2 on a square lattice of spacing 3 with a jitter of ±1.5 from a fixed seed, `Collider` accepting every layer. The scene has about 2.2 contacts per collider (2183 at 1000, 228 035 at 100 000). Nothing moves, so the step measures detection with resting contacts and no events.
- `BM_StepWithoutColliders` is the same entities without `Collider`: the step costs what the rest of the engine costs, so with minus without is the cost of `Collision`.
- `BM_AllPairs` tests every pair of the posed circles through `shapes2d::overlaps`, in one loop.

## Cost of one step

Median of 5 repetitions, in milliseconds.

| colliders | threads | with `Collider` | without `Collider` | `Collision` | per collider |
|---|---|---|---|---|---|
| 1 000 | 1 | 0.349 | 0.0005 | 0.349 | 354 ns |
| 1 000 | 8 | 0.348 | 0.0005 | 0.348 | 353 ns |
| 10 000 | 1 | 4.07 | 0.0005 | 4.07 | 412 ns |
| 10 000 | 8 | 4.18 | 0.0005 | 4.18 | 424 ns |
| 100 000 | 1 | 46.2 | 0.0005 | 46.2 | 466 ns |
| 100 000 | 8 | 45.7 | 0.0005 | 45.7 | 462 ns |

## Against all pairs

| colliders | all pairs (ms) | grid, 1 thread (ms) | speedup |
|---|---|---|---|
| 1 000 | 0.265 | 0.349 | 0.76× (slower) |
| 10 000 | 26.4 | 4.07 | 6.5× |
| 100 000 | ~2640 (extrapolated) | 46.2 | ~57× |

The all-pairs time at 100 000 is the time at 10 000 multiplied by 100, because the work grows with N²; it was not measured. At 1000 colliders the grid is slower than the loop: the cost of building the buckets is larger than 500 000 distance tests.

## Threads

The step on 8 threads is within 2 % of the step on 1 thread at every size, under the 10 % that would show a gain. Task 2 of the plan kept the broadphase, the narrowphase and the sort serial, and only the gather (`pose` and `bounds`) runs in parallel. The gather is a small part of the step, so the parallel work does not show. Spec §6 leaves the parallel narrowphase to this measurement: the next step is to cut the candidate lists into blocks, test them in parallel and merge in block order.

## Queries

The cost of `ColliderIndex::raycast` and `ColliderIndex::overlapping` per query, against a loop over every collider. There is no pass target: the numbers are the baseline of later changes.

- Commit measured: `583e629`, which holds the benchmark (`PRESET=release ./spur build`); the JSON and this section were committed after it.
- Command: `./spur dev ./build/release/bench/physics2d_bench_queries --benchmark_repetitions=5 --benchmark_report_aggregates_only=true --benchmark_out=docs/reference/benchmarks/physics2d/queries.json`. The tables use the median of the 5 repetitions and the real time (the manual time for `BM_QuerySystem*`).
- Machine: Docker container on WSL2/Windows 11, 12 CPUs at ~3.6 GHz. Threads: 1 and all (`EngineConfig::threadCount` 1 and 0). The host was busy: the load average recorded at the start of the run is 7.97 (5.22, 3.52) on 12 CPUs, so every number is noisier and slower than an idle machine would give; the standard deviations below say by how much.
- Scene: 100 000 circles of radius 2 on the lattice of the contact benchmark (spacing 3, jitter ±1.5, seed 7), `ColliderSettings::cellSize` 4 (about one collider), `Collider` accepting every layer. 10 000 probe entities with origin and direction from a fixed seed; a system in `UpdateAfter` runs them through `eachParallel`, with the mode in a resource.
- Direct benchmarks (`BM_ShortRaycasts`, `BM_NarrowOverlaps`, `BM_LongRaycasts`, `BM_FullWalkRaycasts`, `BM_WideOverlaps`): 1000 queries per iteration, 1 thread, straight on the `ColliderIndex` outside the engine. They are the source of the per-query and speedup figures.
- `BM_QuerySystemRaycasts` and `BM_QuerySystemOverlaps`: 10 000 queries through the probe system, timing only its `eachParallel` call (manual time), on 1 thread and all threads.
- `BM_StepWith*`: the whole fixed step with 10 000 queries, against `BM_StepWithoutQueries` with the probes idle. It is what a frame pays, not a per-query cost.
- Brute force (`BM_BruteForce*`): 1000 queries by a loop over 10 000 posed circles, a smaller N than the 100 000 of the grid on purpose; the loop at 100 000 was not measured.

### Cost of a query

Per query = time per iteration / queries per iteration.

| query | direct, 1 thread | in the system, 1 thread | in the system, all threads | parallel speedup |
|---|---|---|---|---|
| raycast, `maxDistance` 12 | 0.666 µs | 1.67 µs | 0.311 µs | 5.4× |
| overlap, circle of radius 2 | 1.29 µs | 2.35 µs | 0.334 µs | 7.1× |

The system on 1 thread is slower than the direct loop (1.67 µs against 0.666 µs for rays, 2.35 µs against 1.29 µs for overlaps). The system also writes the result of each probe into its buffer and runs through the ECS query and `eachParallel`; the benchmarks do not separate those costs, and the host load adds noise (the standard deviation of the system on 1 thread is 5 % to 8 %, on all threads 16 % to 24 %). The direct column is the cost of the query; the system columns are what a game's probe system pays.

### Cost of a frame

Median of 5 repetitions, in milliseconds per fixed step, with the standard deviation.

| threads | without queries | with 10 000 raycasts | with 10 000 overlaps |
|---|---|---|---|
| 1 | 76.4 (σ 9.5) | 90.7 (σ 33.3) | 103.4 (σ 10.1) |
| all | 98.4 (σ 14.7) | 76.0 (σ 10.9) | 85.0 (σ 7.3) |

The step is dominated by `physics2d.detectContacts` and its noise is larger than the work of the queries: the coefficient of variation of the steps is 8.7 % to 31 %, and the median with queries on all threads is below the one without. These rows do not give a per-query cost; use the table above.

### Long rays, full walks and wide overlaps

| case | per query | note |
|---|---|---|
| raycast, `maxDistance` the scene's diagonal | 0.551 µs | 991 of 1000 rays hit |
| raycast, the same rays, mask matching no collider | 19.6 µs | 0 hits: every ray walks to the edge of the grid or `maxDistance` |
| overlap, `Aabb` 40×40 | 43.8 µs | 202.5 colliders found per query |

The long rays with the full mask stop within a few cells of the first hit, because the lattice has a collider every ~3 units, so that case measures nothing about long walks and no conclusion is drawn from it. The full-walk case visits every cell of the ray's path up to the edge of the grid or `maxDistance` (the ray is clipped to the bounds of the grid) and reads and rejects every entry of those cells by layer. It is a lower bound of a long ray through a populated scene, since the box and shape tests of the colliders it passes are not run, and not of one through an empty scene, which has no entry to read.

### Against brute force

Brute force at N = 10 000 (a smaller N than the 100 000 of the grid; the loop's cost grows linearly with N, but that was not measured). The grid is measured at 100 000, direct, on 1 thread.

| query | brute force, N = 10 000 | grid, N = 100 000 | speedup |
|---|---|---|---|
| raycast, `maxDistance` 12 | 28.3 µs | 0.666 µs | ~43× |
| overlap, circle of radius 2 | 9.24 µs | 1.29 µs | ~7.2× |
| raycast, `maxDistance` the diagonal (full walk) | 27.9 µs | 19.6 µs | ~1.4× |

Spec §4 considers a BVH when the benchmark shows long rays slow on the grid. The plan reads "slow" as slower than the brute force at 10 000. For this scene that is not met: the full walk, the worst case of the grid, costs 19.6 µs against 27.9 µs for the loop at 10 000, and the loop at 100 000 would cost more. The margin is small (1.4×) and the full walk is a lower bound, so a scene where long rays are common would show whether it holds. The speedups compare the grid at ten times the colliders against the loop.

The direct figures vary from run to run. The coefficient of variation of the 5 repetitions (`queries.json`) is 14.8 % for the short ray, 24.2 % for the narrow overlap, 9.3 % for the full walk, 5.2 % for the long ray and 10.3 % for the wide overlap, and 2.2 % for the brute-force ray, 10.7 % for the brute-force long ray and 19.8 % for the brute-force overlap. The overlap speedup (~7.2×) is loose for that reason: its grid figure (24.2 %) and its loop figure (19.8 %) both carry a large spread, so the ratio is not precise. The ray speedup (~43×) rests on figures of 14.8 % and 2.2 %.

## Response

The cost of `physics2d.resolveContacts` and `physics2d.propagateCorrected`, in the whole fixed step. There is no pass target: the numbers are the baseline of later changes.

- Commit measured: `1c9fa7a`, which holds the benchmark (`PRESET=release ./spur build`); the JSON and this section were committed after it.
- Command: `./spur dev ./build/release/bench/physics2d_bench_response --benchmark_repetitions=5 --benchmark_report_aggregates_only=true --benchmark_out=docs/reference/benchmarks/physics2d/response.json`. The tables use the median of the 5 repetitions.
- Machine: Docker container on WSL2/Windows 11, 12 CPUs at ~3.6 GHz. Threads: 1 and 8. The load average at the start of the run was 1.68.
- Scene: the scene of the contact benchmark (circles of radius 2, spacing 3, jitter ±1.5, seed 7, about 2.2 contacts per collider), each with a `Body{0, 0}` and a `Home`. A system in `app::Update` writes `Position` from `Home` and zeroes `Body`, so every measured step has the same contacts and the same corrections.
- `BM_StepWithBodies`: every collider is solid. `BM_StepWithSensors`: every collider has `Sensor`, so detection is the same and the response drops every pair. The difference is the cost of the response plus the writes it causes.
- `resolveContacts` and `propagateCorrected` are the mean milliseconds per step of each system, from `systemTimings()`, in the run with bodies.

Every body is corrected in every step, so this is a dense worst case: a game with few contacts pays far less.

Median of 5 repetitions, in milliseconds per step.

| colliders | threads | bodies | sensors | difference | `resolveContacts` | `propagateCorrected` | CV bodies | CV sensors |
|---|---|---|---|---|---|---|---|---|
| 1 000 | 1 | 0.872 | 0.347 | 0.525 | 0.513 | 0.017 | 0.9 % | 1.7 % |
| 1 000 | 8 | 1.17 | 0.500 | 0.67 | 0.635 | 0.029 | 4.8 % | 3.1 % |
| 10 000 | 1 | 10.2 | 4.25 | 5.95 | 6.14 | 0.190 | 1.5 % | 7.2 % |
| 10 000 | 8 | 12.6 | 5.50 | 7.10 | 7.11 | 0.221 | 0.9 % | 12.7 % |
| 100 000 | 1 | 110 | 47.8 | 62.2 | 64.4 | 2.26 | 3.1 % | 6.4 % |
| 100 000 | 8 | 143 | 74.3 | 68.7 | 82.1 | 2.97 | 7.0 % | 12.9 % |

- The response costs 60 % to 65 % of the detection at 1 thread and almost all of it is `resolveContacts`: `propagateCorrected` is 2 % to 4 % of the difference.
- The response is serial, so 8 threads do not help it, and the step on 8 threads is slower than on 1. The sensor step varies by more than 10 % in two rows, so the difference column is not exact there.
