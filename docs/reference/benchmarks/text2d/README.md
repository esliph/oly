# text2d load and write

[Reference](../../../README.md#reference) · Related: [Benchmark results](../README.md)

The cost of loading a font and of writing text in one frame. There is no pass target: the numbers are the baseline of later changes.

## Method

- Commit measured: `97de0ec`, the commit before the benchmark was added.
- Build: `cmake --preset native-games-release -DOLY_BUILD_BENCH=ON && cmake --build --preset native-games-release --target text2d_bench_text`.
- Command: `./spur dev ./build/native-games-release/bench/text2d_bench_text --benchmark_repetitions=5 --benchmark_report_aggregates_only=true --benchmark_out=docs/reference/benchmarks/text2d/text.json`. The file holds the mean, median, standard deviation and coefficient of variation of each benchmark; the tables below use the median.
- Machine: Docker container on WSL2, 12 CPUs at ~3.6 GHz, one thread.
- Font: Silkscreen Regular (32 KB), Latin-1, from a `MemorySource`, so no disk is read.

## Load

`BM_LoadLatin1`: a new `AssetServer` loads one font until the font and its atlas are loaded. Both loaders pack the glyphs; one rasterizes them.

| pixels | time |
|---|---|
| 20 | 0.28 ms |
| 40 | 0.54 ms |
| 96 | 2.5 ms |

## Write

`BM_Write`: one `Writer::write` of letters that all draw, 80 to a line, into an emptied `TriangleList` that keeps its capacity.

| letters | time | per letter |
|---|---|---|
| 1 000 | 28 µs | 28 ns |
| 10 000 | 280 µs | 28 ns |
