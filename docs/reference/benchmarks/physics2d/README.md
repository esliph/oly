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

- Commit measured: `9e28013`, the commit before the benchmark was added (`PRESET=release ./spur build`).
- Command: `./spur dev ./build/release/bench/physics2d_bench_queries --benchmark_repetitions=5 --benchmark_report_aggregates_only=true --benchmark_out=docs/reference/benchmarks/physics2d/queries.json`. The tables use the median of the 5 repetitions.
- Machine: Docker container on WSL2/Windows 11, 12 CPUs at ~3.6 GHz. Threads: 1 and all (`EngineConfig::threadCount` 1 and 0).
- Scene: 100 000 circles of radius 2 on the lattice of the contact benchmark (spacing 3, jitter ±1.5, seed 7), `ColliderSettings::cellSize` 4 (about one collider), `Collider` accepting every layer. 10 000 probe entities with origin and direction from a fixed seed; a system in `UpdateAfter` runs them through `eachParallel`, with the mode in a resource.
- `BM_StepWithoutQueries` is the same step with the probes idle, so with minus without, divided by 10 000, is the cost of one query. The step costs what `physics2d.detectContacts` costs, about 54 ms, and the query cost is a small difference of two large and noisy numbers (the coefficient of variation of the steps is 2 % to 10 %).
- `BM_StepWithRaycasts`: 10 000 rays of `maxDistance` 12 (three cells). `BM_StepWithOverlaps`: 10 000 `WorldCircle` of radius 2 at the probe origin.
- `BM_LongRaycasts`, `BM_WideOverlaps`: 1000 queries per iteration, on 1 thread, straight on the `ColliderIndex` outside the engine. The long rays have `maxDistance` equal to the scene's diagonal; the wide overlaps are an `Aabb` of 40×40 (10×10 cells).
- `BM_BruteForceRaycasts` and `BM_BruteForceOverlaps`: 1000 queries each, by a loop over 10 000 posed circles. This is a smaller N than the scene above, on purpose: the loop at 100 000 is ten times slower and was not measured.

### Cost of a query inside the step

Median of 5 repetitions, in milliseconds per step; per query is (with − without) / 10 000.

| query | threads | without (ms) | with (ms) | per query |
|---|---|---|---|---|
| raycast, 12 long | 1 | 54.1 | 65.8 | 1.16 µs |
| raycast, 12 long | all | 57.3 | 65.3 | 0.80 µs |
| overlap, circle r 2 | 1 | 54.1 | 66.7 | 1.26 µs |
| overlap, circle r 2 | all | 57.3 | 56.5 | -0.08 µs (not distinguishable from zero) |

The runs on all threads do not show a gain: the standard deviation of the steps without queries is 2.9 ms to 3.8 ms, as large as the whole query work divided by the cores (10 000 queries at ~1.2 µs are ~12 ms on 1 thread). With this measurement the speedup of the parallel queries is not established, only that it is below the noise of the step. A measurement that isolates the system from the step is the next one to take.

### Long rays and wide overlaps

| case | per query | note |
|---|---|---|
| raycast, `maxDistance` the scene's diagonal | 0.488 µs | 991 of 1000 rays hit |
| overlap, `Aabb` 40×40 | 30.3 µs | 202.5 colliders found per query |

The long rays cost the same as the short ones, because the walk ends at the first hit and the lattice has a collider every ~3 units: a ray crosses at most a few cells before it stops. The case does not exercise a long walk through empty cells, which this scene does not have.

### Against brute force

Brute force at N = 10 000 (a smaller N than the 100 000 of the grid; the loop's cost grows linearly with N, but that was not measured). The grid is measured at 100 000, on 1 thread.

| query | brute force, N = 10 000 | grid, N = 100 000, 1 thread | speedup |
|---|---|---|---|
| raycast, 12 long | 22.9 µs | 1.16 µs | ~20× |
| overlap, circle r 2 | 8.14 µs | 1.26 µs | ~6.5× |

The speedup is of the grid at ten times the colliders against the loop: at equal N it would be larger. The long ray (0.488 µs) is faster than the brute-force raycast at 10 000 (22.9 µs), so the condition of spec §4 for considering a BVH (a long ray slower than the brute force at 10 000) is not met in this scene.
