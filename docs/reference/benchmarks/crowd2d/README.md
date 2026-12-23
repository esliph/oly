# crowd2d point grid

[Reference](../../../README.md#reference) · Related: [Benchmark results](../README.md) · [crowd2d](../../plugins/crowd2d.md)

The cost of `crowd2d::PointGrid`, a table of cells with wrapped coordinates, against a grid whose cells cover the bounds of the points. The measurement decides which of the two the plugin uses.

## Method

- Commit measured: `4c37a7f` plus the scene one cell high in the benchmark, which was committed with this record.
- Command: `./spur dev ./build/release/bench/crowd2d_bench_grid --benchmark_repetitions=10 --benchmark_min_time=0.1s --benchmark_enable_random_interleaving=true --benchmark_report_aggregates_only=true --benchmark_out=docs/reference/benchmarks/crowd2d/grid.json`. [`grid.json`](grid.json) holds the mean, median, standard deviation and coefficient of variation; the tables use the median of the real time.
- Machine: Docker container on WSL2, AMD Ryzen 5 5600GT, 12 CPUs. One thread.
- The host was not fully idle: the load average at the start was 1.05. The coefficient of variation of the steps was 3 to 15 %, with one of 24 %, and up to 31 % in the builds.
- Scene: agents at uniform random places from a fixed seed, in a square of side `sqrt(agents * pi * 900 / neighbours)` or in a strip 180 or 30 units high with the same area. The narrower strip is one cell high. The neighbour is `{x, y, velocityX, velocityY, entity}`, the radius and `cellSize` are 30, and each visit sums the velocity.
- A step is one `build` and one search per agent, with no engine. `BoundsGrid` is in `plugins/crowd2d/native/bench/bounds_grid.hpp`: while it has more than `max(64, 4 * count)` cells, their size doubles.
- Both grids found the same number of neighbours in every scene.

## Square world

One step, in ms.

| agents | neighbours | table | by bounds | ratio |
|---|---|---|---|---|
| 3 000 | 8 | 0.352 | 0.350 | 1.00 |
| 3 000 | 32 | 0.982 | 1.01 | 0.98 |
| 26 000 | 8 | 3.86 | 3.75 | 1.03 |
| 26 000 | 32 | 10.3 | 10.1 | 1.02 |

## Strip 180 units high

| agents | neighbours | table | by bounds | ratio |
|---|---|---|---|---|
| 3 000 | 8 | 0.543 | 0.324 | 1.68 |
| 3 000 | 32 | 0.936 | 0.966 | 0.97 |
| 26 000 | 8 | 7.19 | 3.55 | 2.03 |
| 26 000 | 32 | 13.9 | 9.47 | 1.46 |

## Strip 30 units high

| agents | neighbours | table | by bounds | ratio |
|---|---|---|---|---|
| 3 000 | 8 | 0.596 | 0.119 | 5.03 |
| 3 000 | 32 | 0.975 | 0.408 | 2.39 |
| 26 000 | 8 | 8.60 | 1.93 | 4.45 |
| 26 000 | 32 | 13.2 | 4.17 | 3.16 |

In both strips the difference is in the search: the builds of the two grids cost within 12 % of each other. An agent near an edge has fewer neighbours than the column says, about 5.6 instead of 8 in the strip 30 units high.

## Verdict

The table stays. The rule was: replace it when `BM_TableStep/26000/8/0` and `BM_TableStep/26000/32/0` are both more than 1.2 times the grid by bounds. They are 1.03 and 1.02. Two earlier runs of the square world gave 1.01 and 1.17, and 1.04 and 0.94.

The strips are the cost of that choice, and it grows as the world gets narrower. The numbers of columns and rows of the table come from the number of points, not from the shape of the world, so a narrow world folds many columns onto the same places. In exchange, the table keeps its memory and its cell size when one agent runs far away; the grid by bounds makes its cells grow.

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
