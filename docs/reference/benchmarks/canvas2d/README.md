# canvas2d frame cost

[Reference](../../../README.md#reference) · Related: [Benchmark results](../README.md)

The cost of a frame whose triangle list `canvas2d` fills again from zero, against the number of vertices. There is no pass target: the numbers are the baseline of later changes.

## Method

- Commit measured: `34deda7`, the commit before the benchmark was added.
- Commands:

```sh
./spur dev sh -c 'cmake --preset native-games-release -DOLY_BUILD_BENCH=ON && cmake --build --preset native-games-release --target canvas2d_bench_frame'
./spur dev env SDL_VIDEO_DRIVER=offscreen ./build/native-games-release/bench/canvas2d_bench_frame --benchmark_repetitions=5 --benchmark_report_aggregates_only=true --benchmark_out=docs/reference/benchmarks/canvas2d/frame.json
```

- Machine: Docker container on WSL2, AMD Ryzen 5 5600GT, 12 CPUs at ~3.6 GHz. The GPU is a Vulkan driver on the CPU.
- Scene: quads of 2 units over a logical area of 320 × 200, one solid batch, vsync off. `extractNanoseconds` is the system that fills the list; `renderNanoseconds` is `Statistics::renderNanoseconds`, the CPU time of the draw system.

## Results

Median of 5 repetitions.

| vertices | extraction | per vertex | draw system (CPU) | GPU |
|---|---|---|---|---|
| 1 000 | 4.7 µs | 4.7 ns | 30 µs | not measured yet |
| 10 000 | 36 µs | 3.6 ns | 48 µs | not measured yet |
| 100 000 | 339 µs | 3.4 ns | 495 µs | not measured yet |
| 1 000 000 | 5.50 ms | 5.5 ns | 6.03 ms | not measured yet |

The coefficient of variation reached 29% in the draw system and 20% in the extraction, so only the order of magnitude compares across runs.
