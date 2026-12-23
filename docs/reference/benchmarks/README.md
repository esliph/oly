# Benchmark results

[Reference](../../README.md#reference) · How to run: [Run the benchmarks](../../how-to/contributor/run-benchmarks.md)

The recorded results of the engine's benchmarks and the status of the ECS performance targets. A target is a ratio against a baseline measured in the same run, never an absolute number.

## ECS targets

| Target | Requirement | Status |
|---|---|---|
| NF-P1 | iterate 1M entities in one archetype ≤ 1.10× the manual SoA | met (~0.82) |
| NF-P2 | the same across 64 archetypes ≤ 1.25× | met (~1.08) |
| NF-P3 | `eachBlock` inner loop vectorized | met |
| NF-P4 | `add`/`remove` with cached edge: zero allocations and zero hash | met |
| NF-P5 | flush of N coalesced adds ≥ 2× faster than direct adds | at the noise limit at N = 1000; **not met** at N = 100000 |

The requirements are in the [ECS spec](../../superpowers/specs/2026-10-16-ecs-archetype-spec.md).

## Boundary costs

No numeric target. Details in [`bridge/README.md`](bridge/README.md).

- The C++ loop inside WASM runs at ~0.6–1.3 ns/entity. The same loop in TypeScript through the views is ~10–15× higher.
- The per-element `get`/`set` accessor is the main cost in TypeScript; `raw()` access is within ~1.1–1.5× of a manual `Float32Array` at N ≥ 10⁴.
- A C++ → JS callback costs ~40–50 ns per TypeScript system. Interleaving C++ and TypeScript systems in one phase costs no more than the number of calls.

## Where the results live

| Folder | Contents |
|---|---|
| `ecs/` | ECS targets and the `perf stat` of the fragmented iteration; this page reads them |
| `bridge/` | the WASM↔TS boundary, the loop and the events: [`bridge/README.md`](bridge/README.md) |
| `wasm/` | runs (`runs/`) and generated code (`codegen/`) of the native × WASM ladder |
| `physics2d/` | the cost of contact detection against all pairs, and of the contact response: [`physics2d/README.md`](physics2d/README.md) |
| `crowd2d/` | the cost of the point grid against one by bounds: [`crowd2d/README.md`](crowd2d/README.md) |
| `canvas2d/` | the cost of a frame that rebuilds its triangles: [`canvas2d/README.md`](canvas2d/README.md) |
| `text2d/` | the cost of loading a font and of writing text: [`text2d/README.md`](text2d/README.md) |
| `recorder/` | what recording adds to a 1080p frame: [`recorder/README.md`](recorder/README.md) |
| `enxame/` | the phase baselines and comparisons of the validation game: [`enxame/README.md`](enxame/README.md), and the window with `render2d`: [`enxame/render2d-window.md`](enxame/render2d-window.md) |

| Benchmarks | Where |
|---|---|
| `ecs_bench_iterate`, `ecs_bench_transitions`, `ecs_bench_fragmented`, `ecs_bench_flush`, `ecs_bench_snapshot` | `engine/runtime/ecs/bench/` |
| `essentials2d_bench_propagation` | `plugins/essentials2d/native/bench/` |
| `crowd2d_bench_grid` | `plugins/crowd2d/native/bench/` |
| `canvas2d_bench_frame` | `plugins/canvas2d/native/bench/` |
| `physics2d_bench_contacts` | `plugins/physics2d/native/bench/` |
| `physics2d_bench_response` | `plugins/physics2d/native/bench/` |
| `text2d_bench_text` | `plugins/text2d/native/bench/` |
| `sdl_renderer_bench_readback` | `plugins/sdl_renderer/native/bench/` |
| `render2d_bench_readback` | `plugins/render2d/native/bench/` |
| `recorder_bench_image` | `plugins/recorder/native/bench/` |
| `boundary.ts`, `loop.ts`, `events.ts` | `engine/testing/bench/` |

`tools/bench_ratio.py` computes the ratios. No result of `ecs_bench_snapshot` or `essentials2d_bench_propagation` is recorded here.

## ECS result files

Machine: Docker container (gcc:14) on WSL2/Windows 11, 12 CPUs at ~3.6 GHz, L1d 32 KiB, L2 512 KiB, L3 16 MiB. `BM_DirectAdds` has measured from 60 to 120 ns/entity between runs on this machine; only ratios measured in the same run compare. Reference commit for the numbers below: `1b1e8ce`. Before the modularization the executables were named `bench_iterate`, `bench_transitions`, `bench_fragmented` and `bench_flush`.

| File | Contents | Target |
|---|---|---|
| `ecs/m0_iterate_single_soa.json` | SoA baseline (task 2) | — |
| `ecs/m2_transitions.json` | Transitions with cached and cold edges (task 11) | NF-P4 |
| `ecs/m3_iterate.json` | ECS vs SoA iteration (task 14) | NF-P1, NF-P2 |
| `ecs/m3_fragmented.json` | Fragmented iteration (task 14) | NF-P3 |
| `ecs/m3_vectorization.txt` | Vectorization report of the iteration loop | — |
| `ecs/m4_flush.json` | Coalesced flush vs direct adds (task 18) | NF-P5 |
| `ecs/m5_perf_fragmented.txt` | `perf stat` of `BM_IterateFragmented/A` (task 20) | — |
| `ecs/e1_iterate.json`, `ecs/e1_fragmented.json`, `ecs/e1_flush.json` | Re-run after `RawQuery`/`addRaw` (engine phase 1, task 2) | NF-P1, NF-P2, NF-P5 |
| `bridge/boundary_phase1.json` | The engine's WASM↔TS boundary (engine phase 1, task 8) | — |
| `ecs/r1_iterate.json`, `ecs/r1_fragmented.json`, `ecs/r1_flush.json` | Re-run after the modularization into Oly modules (task 10) | NF-P1, NF-P2, NF-P5 |
| `bridge/boundary_oly.json` | WASM↔TS boundary after the modularization | — |
| `bridge/loop_phase2.json` | Cost of the phase 2 loop: empty systems, interleaving and boundary inside the loop | — |
| `bridge/events_phase3.json` | Cost of the phase 3 events: per-batch handler (C++ and TS) and emission from C++ and from TS | — |

`RawQuery` and `addRaw` are the old names of `QueryById` and `addById`.

## NF-P5 status

`BM_FlushCoalesced/1000` / `BM_DirectAdds/1000` ≈ 0.50 (at the limit); `BM_FlushCoalesced/100000` / `BM_DirectAdds/100000` ≈ 0.85: **the 2× target is not met at N = 100000 on this machine.** The flush costs ~29 ns/entity at N = 1000 and ~50 ns at N = 100000. At N = 100000 the command buffer holds 9.6 MB (96 B per entity).

## `iterate_fragmented` under `perf stat` (1M entities, `relwithdebinfo`)

The events are divided by iterations × 1M and include building the world, so the per-entity values are upper bounds.

| A (archetypes) | ns/entity | cache-misses/entity | L1d-misses/entity |
|---:|---:|---:|---:|
| 1 | 1.28 | 0.021 | 0.59 |
| 8 | 1.35 | 0.024 | 0.57 |
| 64 | 1.15 | 0.025 | 0.59 |
| 512 | 1.32 | 0.071 | 0.70 |
| 4096 | 2.54 | 0.275 | 0.80 |

Up to 512 archetypes (2048 entities per block) the per-entity cost is flat; at 4096 (244 entities per block) the time doubles and last-level cache misses rise ~13× relative to A = 1. Raw data in `ecs/m5_perf_fragmented.txt`.

## Re-run after `RawQuery`/`addRaw` (engine phase 1)

Ratios of the medians in `ecs/e1_*.json`: `BM_IterateSingle_ECS/1000000` / SoA = 0.82 (NF-P1 ≤ 1.10); `BM_IterateFragmented/64` / SoA = 0.71 (NF-P2 ≤ 1.25); `BM_FlushCoalesced/1000` / `BM_DirectAdds/1000` = 0.44 (NF-P5 ≤ 0.5); `BM_FlushCoalesced/100000` / `BM_DirectAdds/100000` = 0.95 (target not met at N = 100000).

Noise: full runs of the same binary gave ECS/SoA at 1M between 0.82 and 1.31 (the runs filtered at 1M gave 0.86, 0.99 and 0.96), and the flush at N = 1000 between 0.44 and 0.59. `master`'s `bench_flush` measured right after, next to the branch: 0.55 / 0.59 / 0.57 on `master` against 0.51 / 0.44 / 0.59 on the branch, with the flush path unchanged. The range ~0.45–0.6 at N = 1000 is the precision of this machine. The recorded files are representative runs, not the best of a draw.

`BM_IterateSingle_RawQuery/N` / `BM_IterateSingle_ECS/N`: 1.005 (1000), 1.010 (10000), 0.902 (100000), 1.043 (1000000).

## Re-run after the modularization (Oly, r1)

Ratios of the medians in `ecs/r1_*.json` (`ecs_bench_*`, `release` preset): `BM_IterateSingle_ECS/1000000` / SoA = 0.82 (NF-P1 ≤ 1.10); `BM_IterateFragmented/64` / SoA = 1.08 (NF-P2 ≤ 1.25); `BM_FlushCoalesced/1000` / `BM_DirectAdds/1000` = 0.53 (NF-P5 ≤ 0.5); `BM_FlushCoalesced/100000` / `BM_DirectAdds/100000` = 0.90 (target not met at N = 100000).

NF-P5 at N = 1000 measured above 0.5 in three consecutive runs (0.52, 0.57, 0.53). The `bench_flush` of the commit before the refactoring (`1ad7e0e`), measured interleaved with the current `ecs_bench_flush` on the same machine: 0.53 / 0.45 / 0.53 before against 0.50 / 0.53 / 0.51 after. The ranges overlap, inside the 0.44–0.59 seen before. `BM_IterateSingle_QueryById/1000000` / `BM_IterateSingle_ECS/1000000` = 1.15 in this run (1.04 in phase 1); this ratio has no target.
