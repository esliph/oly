# recorder frame cost

[Reference](../../../README.md#reference) · Related: [Benchmark results](../README.md), [recorder](../../plugins/recorder.md)

The time that recording adds to a frame of 1920 × 1080 pixels. There is no pass target: the video has its own clock, so a slow recording changes how long it takes, not what it holds.

## Method

- Commit measured: `6c61dfa`, the commit before the benchmarks were added, with the one line that lets it build without asserts.
- Commands:

```sh
./spur dev sh -c 'cmake --preset native-games-release -DOLY_BUILD_BENCH=ON && cmake --build --preset native-games-release --target sdl_renderer_bench_readback render2d_bench_readback recorder_bench_image'
./spur dev env SDL_VIDEO_DRIVER=dummy ./build/native-games-release/bench/sdl_renderer_bench_readback --benchmark_repetitions=10 --benchmark_report_aggregates_only=true --benchmark_out=docs/reference/benchmarks/recorder/sdl_renderer.json
./spur dev env SDL_VIDEO_DRIVER=offscreen ./build/native-games-release/bench/render2d_bench_readback --benchmark_repetitions=10 --benchmark_report_aggregates_only=true --benchmark_out=docs/reference/benchmarks/recorder/render2d.json
./spur dev env SDL_VIDEO_DRIVER=dummy ./build/native-games-release/bench/recorder_bench_image --benchmark_repetitions=10 --benchmark_report_aggregates_only=true --benchmark_out=docs/reference/benchmarks/recorder/recorder.json
```

- Machine: Docker container on WSL2, AMD Ryzen 5 5600GT, 12 CPUs at ~3.6 GHz.
- **Both devices ran on the CPU.** The `dummy` driver gives `sdl_renderer` its software renderer, and `render2d` ran on a Vulkan driver on the CPU. A machine with a GPU gives other numbers.
- `BM_Frame/0` and `BM_Frame/1`, in each device: a frame with nothing drawn and vsync off, without and with a receiver that ignores the image. Their difference is the readback.
- `BM_Image`, in `recorder`: a device that hands over an image that is already in memory, and a program that reads it from the pipe and drops it in the place of `ffmpeg`. It is the copy and the write, without the encoding.

## Results

Median of 10 repetitions, wall-clock time.

| device | frame | frame with a receiver | readback |
|---|---|---|---|
| `sdl_renderer` | 0.30 ms | 12.2 ms | 11.9 ms |
| `render2d` | 3.17 ms | 4.84 ms | 1.7 ms |

`BM_Image`: 9.4 ms.

The time added to a frame is the readback of the device plus `BM_Image`: about 21 ms with `sdl_renderer` and about 11 ms with `render2d`, plus whatever the encoder makes the game wait. `ffmpeg` runs beside the game, and the game waits for it only when the pipe is full.
