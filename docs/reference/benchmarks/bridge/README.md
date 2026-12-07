# WASM↔TS boundary benchmarks

[Reference](../../../README.md#reference) · Related: [Benchmark results](../README.md) · How to run: [Run the benchmarks](../../../how-to/contributor/run-benchmarks.md)

The cost of crossing between the C++ core in WASM and the TypeScript client: a loop over entities, the systems of the loop, events, and the script invoker. No section has a numeric target ([engine design](../../../superpowers/specs/2026-11-09-game-engine-design.md), §7).

## Environment

AMD Ryzen 5 5600GT (12 threads), WSL2/Docker, Emscripten 3.1.74 (Release, asserts off), node 20.18.0, V8 11.3.244.8-node.23. Cache: L1d 32 KiB, L2 512 KiB, L3 16 MiB. Every section below ran in this environment; the ratios and the spread compare, the absolute numbers do not.

## Boundary — engine phase 1

Raw result: `boundary_phase1.json` (commit `e8b564c`, 2026-11-09), from `engine/testing/bench/boundary.ts`, built with the `wasm-engine-release` preset of that commit.

### Protocol

The same operation in four variants, `position += velocity * deltaTime` (`deltaTime = fround(1/60)`), over N entities `Position {0, 0}` and `Velocity {1, 2}` in one archetype, one `World` per variant:

1. `cpp`: `fixtureMove(world, deltaTime)`, one call across the boundary;
2. `ts-engine`: `eachBlock` with `get`/`set`;
3. `ts-engine-raw`: `eachBlock` with `raw()`;
4. `ts-manual`: four `Float32Array`s, no engine (baseline).

Per N: 50 warm-up iterations per variant and 10 interleaved rounds, the order of the variants rotating every round. Each measurement is `ceil(4e6 / N)` iterations timed with `performance.now()`, in ns/entity. Median per variant; ratios over the medians. At the end, each variant's `x` is checked against the f32 simulation of the accumulated value (relative tolerance 1e-3); a divergence exits with 1.

### Results (ns/entity, median [min–max] of 10 rounds)

| N | working set (engine) | fits in | cpp | ts-engine | ts-engine-raw | ts-manual |
|---:|---:|---|---:|---:|---:|---:|
| 1000 | 24 KB | L1d | 0.71 [0.68–1.04] | 8.42 [8.19–11.21] | 6.00 [5.61–6.20] | 0.94 [0.92–1.22] |
| 10000 | 240 KB | L2 | 0.62 [0.61–0.89] | 8.29 [7.75–8.81] | 4.60 [4.43–5.98] | 4.14 [4.09–4.29] |
| 100000 | 2.4 MB | L3 | 0.63 [0.62–0.68] | 9.89 [9.21–10.89] | 6.29 [5.74–7.39] | 5.28 [5.13–6.57] |
| 1000000 | 24 MB | does not fit (> L3) | 1.12 [0.97–1.48] | 10.70 [10.35–11.47] | 7.55 [7.07–8.47] | 5.22 [5.11–5.90] |

The engine's working set is N × (8 + 8 + 8) B (`Position` read and written, `Velocity` read); `ts-manual` touches 16 B/entity.

| N | ts-engine / ts-manual | ts-engine / cpp | ts-engine-raw / ts-manual |
|---:|---:|---:|---:|
| 1000 | 8.93 | 11.90 | 6.37 |
| 10000 | 2.01 | 13.43 | 1.11 |
| 100000 | 1.87 | 15.75 | 1.19 |
| 1000000 | 2.05 | 9.59 | 1.45 |

### Reading

- `eachBlock` crosses the boundary once per call. C++ in WASM runs at ~0.6–1.1 ns/entity; TypeScript through the views is 10–16× above that.
- `ts-engine-raw` is ~1.4–1.8× faster than `ts-engine` (4.6 against 8.3 ns at N = 10000). With `raw()` the loop is within 1.1–1.45× of the manual `Float32Array` at N ≥ 10000. At N = 1M the remaining difference matches the stride of 2 instead of 1 and the 24 B against 16 B per entity.
- At N = 1000 `ts-manual` runs at 0.94 ns, in L1 and vectorized by the JIT, which inflates the ratios against it (8.9 and 6.4). At N ≥ 10000 `ts-manual` jumps to ~4–5 ns; the cause was not investigated.

## Boundary after the modularization

Raw result: `boundary_oly.json`. The same protocol, with `OlyWorld`/`olyQueryBegin` and `@oly/core`; the labels `ts-engine` and `ts-engine-raw` are kept.

| N | ts-engine / ts-manual (phase 1 → Oly) | ts-engine / cpp | ts-engine-raw / ts-manual |
|---:|---:|---:|---:|
| 1000 | 8.93 → 9.34 | 11.90 → 12.85 | 6.37 → 5.41 |
| 10000 | 2.01 → 2.17 | 13.43 → 13.79 | 1.11 → 1.22 |
| 100000 | 1.87 → 1.70 | 15.75 → 14.42 | 1.19 → 1.07 |
| 1000000 | 2.05 → 1.94 | 9.59 → 10.48 | 1.45 → 1.38 |

Every difference is within the environment's ±15 % spread.

## Loop cost — phase 2

Raw result: `loop_phase2.json` (commit `fca8946`, 2026-11-10), from `engine/testing/bench/loop.ts`. The protocol of `boundary.ts`: warm-up, 10 rounds with the order of the variants rotating, median. One fixed step per `frame` (`frame(k / 60)`), no `Render` system.

### Empty systems (ns per step)

| K | zero | cpp (K × `noop`) | ts (K × empty TS system) | ts / cpp | ns per callback |
|---:|---:|---:|---:|---:|---:|
| 1 | 90 | 94 | 135 | 1.43 | 40.3 |
| 4 | 108 | 119 | 315 | 2.66 | 49.1 |
| 16 | 100 | 181 | 985 | 5.44 | 50.2 |
| 64 | 86 | 407 | 2846 | 6.99 | 38.1 |

### Interleaving C++ and TS systems (K/2 of each, ns per step)

| K | alternating | grouped | alternating / grouped |
|---:|---:|---:|---:|
| 4 | 191 | 189 | 1.01 |
| 16 | 473 | 490 | 0.97 |
| 64 | 1797 | 1792 | 1.00 |

### Boundary inside the loop (ns per entity)

| N | cpp-loop | ts-loop | ts-manual | ts-loop / ts-manual | ts-loop / cpp-loop |
|---:|---:|---:|---:|---:|---:|
| 1000 | 1.18 | 20.43 | 1.07 | 19.03 | 17.35 |
| 10000 | 0.80 | 11.20 | 5.69 | 1.97 | 14.05 |
| 100000 | 0.67 | 8.77 | 4.44 | 1.97 | 13.11 |
| 1000000 | 1.32 | 9.77 | 5.61 | 1.74 | 7.39 |

### Reading

- A callback into an empty TypeScript system costs ~40–50 ns. A `frame` with no system costs ~90–110 ns.
- `alternating` and `grouped` tie (ratio ~1.0): interleaving costs no more than the number of calls.
- A TypeScript system with `eachBlock` and views, inside the loop, runs at 8–11 ns/entity at N ≥ 10000, the range of `boundary.ts`'s `ts-engine`: ~2× `ts-manual` and 7–14× the C++ loop.
- At N = 1000 `ts-loop` (20 ns/entity) is ~2× `boundary.ts`'s `ts-engine` (~10 ns); not investigated. `ts-manual` is anomalous at N = 1000 here too.

## Event cost — phase 3

Raw result: `events_phase3.json` (commit `3d331a8`, 2026-11-11), from `engine/testing/bench/events.ts`. The protocol of `loop.ts`: 200 warm-up steps, 10 rounds with the order of the variants rotating, median, one fixed step per `frame`. Each sample runs ~1 000 000 events (`ceil(1e6 / N)` steps), N `Ping` events per step. The benchmark checks the sum of `value` read by the handlers (N × steps) and exits with 1 when it diverges.

### Per-batch handler (ns per event)

Emission always through the native system `emitPings`. `none`: no handler; `cpp`: `addNativeHandler(Ping, "sumPing")`; `ts`: a TypeScript handler that sums `value` through `batch.read()`. The last column is `(ts − cpp) × N`: the extra cost of the TypeScript handler per batch, in ns per step.

| N | none | cpp | ts | ts / cpp | (ts − cpp) ns/batch |
|---:|---:|---:|---:|---:|---:|
| 16 | 21.74 | 22.96 | 35.52 | 1.55 | 201 |
| 256 | 15.00 | 16.20 | 19.76 | 1.22 | 911 |
| 4096 | 14.52 | 14.50 | 18.98 | 1.31 | 18333 |

### Emission (ns per event)

Both with `sumPing`. `cpp`: native `emitPings`; `ts`: a TypeScript system with N × `context.emit(Ping, { value: 1 })`.

| N | cpp | ts | ts / cpp |
|---:|---:|---:|---:|
| 16 | 21.34 | 169.70 | 7.95 |
| 256 | 14.23 | 170.49 | 11.98 |
| 4096 | 14.20 | 172.41 | 12.14 |

### Reading

- The callback of a TypeScript handler costs ~150–200 ns per batch (N = 16: 201 ns, of which ~16 × 4 ns are reads), ~4× the call of an empty TypeScript system. Each batch creates the `EventBatch`, calls `sync()`, and unlocks and locks the `World`. The cost is paid once per handler per round.
- Reading an event through the views costs ~4 ns per field (N = 4096: 18.98 − 14.50 ≈ 4.5 ns/event). Over the whole step the TypeScript handler stays at 1.2–1.6× C++.
- Emitting and dispatching in C++ costs ~14 ns/event with no handler; not investigated.
- Emitting from TypeScript costs ~170 ns/event, ~155 ns more than in C++: one crossing per event, plus validation and the write of the value to the scratch area.

## Per-engine script invoker

Raw results: `loop_callback_before_{1,2,3}.json` and `events_callback_before_{1,2,3}.json` (commit `874f2bb`, the commit before the per-engine invoker), `loop_callback_after_{1,2,3}.json` and `events_callback_after_{1,2,3}.json` (commit `8c9ac8e`, with `olyEngineSetScriptInvoker` and the web host's invoker). From `engine/testing/bench/loop.ts` and `events.ts`, 3 runs of each build, interleaved (before, after, before, after, ...), both with `wasm-games-release`.

Only the `ts` variants are compared: they cross the script callback. The tables give the median of each run (`ts` variant), the median of the 3 runs, and the ratio of the medians.

### Empty TS systems (ns per step)

| K | before (3 runs) | after (3 runs) | median before | median after | after / before (medians) | per-run after / before |
|---:|---|---|---:|---:|---:|---|
| 1 | 213 / 160 / 164 | 159 / 161 / 160 | 164 | 160 | 0.98 | 0.75 / 1.01 / 0.98 |
| 4 | 325 / 321 / 315 | 300 / 310 / 289 | 321 | 300 | 0.94 | 0.92 / 0.97 / 0.92 |
| 16 | 912 / 879 / 800 | 792 / 784 / 775 | 879 | 784 | 0.89 | 0.87 / 0.89 / 0.97 |
| 64 | 3150 / 3082 / 2752 | 2960 / 2980 / 2910 | 3082 | 2960 | 0.96 | 0.94 / 0.97 / 1.06 |

### TS handler (ns per event)

| N | before (3 runs) | after (3 runs) | median before | median after | after / before (medians) | per-run after / before |
|---:|---|---|---:|---:|---:|---|
| 16 | 42.23 / 39.52 / 36.55 | 36.28 / 36.93 / 37.30 | 39.52 | 36.93 | 0.93 | 0.86 / 0.93 / 1.02 |
| 256 | 24.90 / 21.91 / 19.61 | 19.94 / 19.14 / 19.83 | 21.91 | 19.83 | 0.91 | 0.80 / 0.87 / 1.01 |
| 4096 | 19.78 / 18.14 / 18.11 | 18.25 / 18.05 / 17.70 | 18.14 | 18.05 | 0.99 | 0.92 / 0.99 / 0.98 |

### Callback cost (ns per callback, median of 3 runs)

| K | before | after | after / before |
|---:|---:|---:|---:|
| 1 | 47.6 | 44.5 | 0.93 |
| 4 | 45.8 | 41.4 | 0.90 |
| 16 | 42.1 | 37.3 | 0.88 |
| 64 | 40.5 | 39.5 | 0.97 |

### Reading

- The ratio of the medians is between 0.89 and 0.99 in every row, inside the ±15 % spread of the environment: no change larger than the spread. The ratios are medians of 3 runs, not a test of significance.
- The per-run ratios go from 0.75 to 1.06. The first `before` run of `loop` K = 1 (213 ns) and of `events` N = 256 (24.90 ns) are the highest of their rows, and those rows have the lowest per-run ratios (0.75 and 0.80).
- An earlier measurement with one `before` run and one `after` run at a time gave rows from 0.88 to 1.43; it is not kept.
