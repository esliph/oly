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
