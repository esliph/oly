# Run the benchmarks

[Docs](../../README.md#how-to-guides)

Measure the engine and record the result in `docs/reference/benchmarks/`. This page assumes the images are built ([Set up the toolchain](set-up-the-toolchain.md)). The host is noisy (Docker on WSL2): compare ratios measured in the same run, never the absolute times of two runs.

## 1. Run an ECS benchmark

```sh
PRESET=release ./spur build
./spur dev ./build/release/bench/ecs_bench_iterate --benchmark_repetitions=10 --benchmark_report_aggregates_only=true --benchmark_out=docs/reference/benchmarks/ecs/<file>.json
```

The executables in `build/release/bench/` are `ecs_bench_iterate`, `ecs_bench_transitions`, `ecs_bench_fragmented`, `ecs_bench_flush`, `ecs_bench_snapshot`, `essentials2d_bench_propagation`, `physics2d_bench_contacts`, `physics2d_bench_queries`, `physics2d_bench_response` and `crowd2d_bench_grid`. `canvas2d_bench_frame` needs the native host and is built apart ([canvas2d frame cost](../../reference/benchmarks/canvas2d/README.md#method)). Their sources are in `engine/runtime/ecs/bench/`, `plugins/essentials2d/native/bench/`, `plugins/physics2d/native/bench/` and `plugins/crowd2d/native/bench/`.

## 2. Compute a ratio

```sh
./spur dev python3 -I tools/bench_ratio.py --json docs/reference/benchmarks/ecs/<file>.json --name <bench> --baseline <bench> --max <ratio>
```

It compares the medians of two benchmarks of the same file, so the run needs `--benchmark_repetitions`. It prints `ratio=<x>` and exits with 0 when the ratio is at most `--max`, 1 when it is greater and 2 when a name is not in the file.

The `/bench-compare <prefix>` skill runs steps 1 and 2 for the targets NF-P1, NF-P2 and NF-P5 and records the result.

## 3. Run a WASM benchmark

The boundary, loop and event benchmarks are `engine/testing/bench/boundary.ts`, `loop.ts` and `events.ts`. They run in Node against the fixture game built in Release:

```sh
./spur ts
PRESET=wasm-games-release ./spur build
./spur wasm node engine/testing/dist/bench/boundary.js --module build/wasm-games-release/games/fixture_game.mjs --out docs/reference/benchmarks/bridge/<file>.json --commit $(git rev-parse --short HEAD)
```

Replace `boundary.js` with `loop.js` or `events.js` for the other two.

## 4. Run the other tools

- `tools/perf_fragmented.sh <ecs_bench_fragmented> <output>` runs `perf stat` on `BM_IterateFragmented` for 1, 8, 64, 512 and 4096 archetypes and writes one CSV line per count. Run it in the privileged `perf` service of `docker-compose.yaml`, on the `relwithdebinfo` build.
- `tools/run_ladder.sh <rounds> <bench> [variants...]` runs the native and WASM variants interleaved and writes one JSON per round and variant into `docs/reference/benchmarks/wasm/runs/<bench>/`. Run it on the host, with every preset of the variants already built.

## See also

- [Benchmark results](../../reference/benchmarks/README.md): the targets and the recorded runs.
- [Commands](../../reference/contributor/commands.md): the `./spur` tasks and presets.
- [The cost model](../../explanation/cost-model.md): what the numbers mean for a game.
- [Keep the hot path fast](../keep-the-hot-path-fast.md).
