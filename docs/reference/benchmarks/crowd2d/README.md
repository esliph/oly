# crowd2d point grid

[Reference](../../../README.md#reference) · Related: [Benchmark results](../README.md) · [crowd2d](../../plugins/crowd2d.md)

The cost of `crowd2d::PointGrid`, a table of cells with wrapped coordinates, against a grid whose cells cover the bounds of the points. The measurement decides which of the two the plugin uses.

## Method

- Commit measured: `cd8ba44` plus the benchmark, which was committed with this record.
- Command: `./spur dev ./build/release/bench/crowd2d_bench_grid --benchmark_repetitions=10 --benchmark_min_time=0.1s --benchmark_enable_random_interleaving=true --benchmark_report_aggregates_only=true --benchmark_out=docs/reference/benchmarks/crowd2d/grid.json`. [`grid.json`](grid.json) holds the mean, median, standard deviation and coefficient of variation; the tables use the median of the real time.
- Machine: Docker container on WSL2, AMD Ryzen 5 5600GT, 12 CPUs. One thread.
- The host was not fully idle: the load average at the start was 0.58, and a second container appeared during the run. The coefficient of variation of the steps was 2 to 12 %, and up to 27 % in some builds of 26 000 agents.
- Scene: agents at uniform random places from a fixed seed, in a square of side `sqrt(agents * pi * 900 / neighbours)` or in a strip 180 units high with the same area. The neighbour is `{x, y, velocityX, velocityY, entity}`, the radius and `cellSize` are 30, and each visit sums the velocity.
- A step is one `build` and one search per agent, with no engine. `BoundsGrid` is in `plugins/crowd2d/native/bench/bounds_grid.hpp`: while it has more than `max(64, 4 * count)` cells, their size doubles.
- Both grids found the same number of neighbours in every scene.

## Square world

One step, in ms.

| agents | neighbours | table | by bounds | ratio |
|---|---|---|---|---|
| 3 000 | 8 | 0.354 | 0.337 | 1.05 |
| 3 000 | 32 | 1.00 | 1.00 | 1.01 |
| 26 000 | 8 | 3.80 | 3.64 | 1.04 |
| 26 000 | 32 | 9.85 | 10.5 | 0.94 |

## Strip 180 units high

| agents | neighbours | table | by bounds | ratio |
|---|---|---|---|---|
| 3 000 | 8 | 0.538 | 0.318 | 1.69 |
| 3 000 | 32 | 0.923 | 0.938 | 0.98 |
| 26 000 | 8 | 7.15 | 3.49 | 2.05 |
| 26 000 | 32 | 14.0 | 9.20 | 1.52 |

The difference is in the search: the builds of the two grids cost within 6 % of each other.

## Verdict

The table stays. The rule was: replace it when `BM_TableStep/26000/8/0` and `BM_TableStep/26000/32/0` are both more than 1.2 times the grid by bounds. They are 1.04 and 0.94. A first run, on a loaded machine and with more noise, gave 1.01 and 1.17.

The strip is the cost of that choice. The table keeps its memory and its cell size when one agent runs far away; the grid by bounds makes its cells grow.

## Against `ColliderIndex`

Measured once, on 2026-12-23, with a throwaway benchmark that was not kept: `release`, Docker on WSL2, 12 CPUs, 5 repetitions. Agents at uniform random places, every `Position` written in every step, separation and alignment within a radius of 30. `ColliderIndex` had circles of radius 0.001, a mask that accepts no pair, `Sensor` and its best cell size. The grid was the one by bounds. Median of the whole fixed step, in ms:

| agents | neighbours | threads | no search | grid | `ColliderIndex` | ratio |
|---|---|---|---|---|---|---|
| 3 000 | 8 | 1 | 0.01 | 0.39 | 1.75 | 4.5 |
| 3 000 | 32 | 1 | 0.01 | 1.11 | 4.50 | 4.0 |
| 26 000 | 8 | 1 | 0.05 | 4.28 | 24.5 | 5.7 |
| 26 000 | 32 | 1 | 0.05 | 10.5 | 66.6 | 6.3 |
| 3 000 | 8 | 8 | 0.16 | 0.34 | 1.21 | 3.5 |
| 3 000 | 32 | 8 | 0.17 | 0.64 | 2.55 | 4.0 |
| 26 000 | 8 | 8 | 0.26 | 1.17 | 7.06 | 6.0 |
| 26 000 | 32 | 8 | 0.25 | 2.36 | 15.5 | 6.6 |

The noise was high, a coefficient of variation up to 36 %: a second run with 8 threads gave ratios from 3.1 to 5.9.
