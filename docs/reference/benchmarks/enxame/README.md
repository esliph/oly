# Enxame baselines and comparisons

[Reference](../../../README.md#reference) · Related: [Benchmark results](../README.md)

What the scenarios of the validation game `games/enxame/` measured at the end of phase 0, the noise of that measurement, and the comparisons of later phases against it. The noise table gives how far from 1 a ratio lies inside the noise.

## Method

- Commit measured (C0): `5eec212`, the commit that completed `games/enxame/compare/`.
- Command: `sh games/enxame/compare/compare.sh 5eec212 5eec212`, an A/A run: the same commit built twice in two worktrees (`oly build --release`), then 10 repetitions of each run, A then B, one process at a time.
- Frozen sizes and steps of each scenario; no step override.
- `--threads <n>` sets the `Engine`'s `threadCount` of a headless run (absent or 0 is the machine's cores; `compare.sh` passes it to B only when `ENXAME_THREADS` is set, so without it B runs on every core). With timing on, each system of the JSON also has `blocks` (the median of the blocks it cut per step) and `busy` (per thread, the median nanoseconds it spent on the blocks of the steps where it took any), so a parallel step shows how the work spread.
- `--trace <file>` writes the [profiler](../../plugins/profiler.md)'s Perfetto trace of the last 600 frames after a headless run. It needs timing on and refuses S4. The profiler records on the same engine that is measured, so a traced run is for looking at, not for comparing.
- `--pipelined` sets `EngineConfig::pipelined` of a headless run: the fixed steps run on the simulation thread while the frame renders. With timing on, the JSON gains `frames`: `count` of measured frames, `overlapping` (frame k overlaps when its render phases, `[renderStart, renderEnd]`, intersect the steps frame k + 1 reports, `[stepsStart, stepsEnd]`), `periodP50` and `periodP99` (nanoseconds from one `frame` call to the next), and `extractP50` and `renderP50` (nanoseconds of the extraction and of the render phases). A sequential run reports `overlapping: 0`.
- `--render-workload` adds the render workload, frozen here: the sprite snapshot of `addDrawExtraction` (the extraction phase, every sprite of the World) and `writeVertices` in `app::Render`, which writes four vertices (the corners, centre ± half the size, and the colour) per sprite into a `VertexBuffer` reserved for `4 * size` vertices. It draws nothing and reads no `World`, so it costs the frame what the CPU side of a draw costs. Without the option a headless run registers no extraction and no render system.
- The harness reads the `World` only after `Engine::waitForSimulation()`: before the hash, the hash trace, the S3 toggles and the S8 waves; and once after the last frame. A pipelined run therefore waits for the steps after every frame of those scenarios, and its `overlapping` is lower there. The S5 clicks go through `Engine::hostInput()`.
- Machine: Docker container (gcc:14) on WSL2/Windows 11, 12 CPUs at ~3.6 GHz, L1d 32 KiB, L2 512 KiB, L3 16 MiB.
- The raw summaries are the `5eec212-aa-<scenario>-<size>.json` files in this folder; each holds every repetition's run.

## Baseline

Median over the 10 repetitions of A, in microseconds. Absolute numbers are context only.

| scenario | size | step p50 (µs) | step p99 (µs) | step max (µs) | slowest systems (median µs) |
|---|---|---|---|---|---|
| S1 | 1000 | 153.0 | 296.9 | 478.6 | `rebuildSpatialHash` 105.7, `moveHorde` 45.5, `propagateTransforms` 0.9 |
| S1 | 10000 | 786.8 | 1537.6 | 2143.4 | `moveHorde` 553.7, `rebuildSpatialHash` 222.6, `propagateTransforms` 6.7 |
| S1 | 100000 | 13836.1 | 16158.7 | 17402.3 | `moveHorde` 12418.8, `rebuildSpatialHash` 1308.6, `propagateTransforms` 99.6 |
| S2 | 50000 | 51.2 | 108.3 | 153.1 | `moveBeltItems` 26.7, `propagateTransforms` 23.3, `runAssemblers` 0.5 |
| S3 | 10000 | 931.8 | 1163.4 | 1530.1 | `moveHorde` 533.6, `rebuildSpatialHash` 204.6, `toggleStatus` 45.5 |
| S5 | 2000 | 24.5 | 209.4 | 1727.2 | `moveHorde` 12.8, `rebuildSpatialHash` 8.0, `fireTurrets` 2.1 |
| S6 | 1000 | 120.2 | 152.3 | 215.1 | `propagateTransforms` 110.9, `moveVehicles` 9.0 |
| S8 | 2000 | 2.3 | 875.4 | 2412.1 | `propagateTransforms` 2.0, `runWaves` 0.0 |

Measures of each scenario:

- **S2**: allocations per step (`operator new` only): p50 21, max 38, 13127 in total.
- **S3**: 1002 transitions per step at p50 (max 1104); the `UpdateAfter` flush costs 135.8 µs at the median.
- **S5**: the world hash is equal in every A run, in every B run and between A and B (`0x21c16d888746fd84`); 42 turrets, no enemy left.
- **S6**: 5000 visited entities; `propagateTransforms` costs 22.2 ns per visited entity. The review measured 26–36 ns, but on children alone: context only.
- **S8**: after the last wave (50), 257 archetypes, 589824 bytes of columns, 5654528 bytes resident (median).

## Noise

Per-pair ratios `B_i / A_i` of the A/A run: both sides are the same commit, so any distance from 1 is noise.

| scenario | size | p50 min | p50 max | p50 IQR | p99 min | p99 max | p99 IQR |
|---|---|---|---|---|---|---|---|
| S1 | 1000 | 0.570 | 1.011 | 0.079 | 0.176 | 1.240 | 0.337 |
| S1 | 10000 | 0.957 | 1.406 | 0.028 | 0.691 | 5.226 | 0.631 |
| S1 | 100000 | 0.924 | 1.023 | 0.029 | 0.385 | 1.131 | 0.045 |
| S2 | 50000 | 0.994 | 1.011 | 0.007 | 0.949 | 1.244 | 0.048 |
| S3 | 10000 | 0.979 | 1.013 | 0.009 | 0.782 | 1.191 | 0.136 |
| S5 | 2000 | 0.992 | 1.013 | 0.010 | 0.903 | 1.143 | 0.017 |
| S6 | 1000 | 0.979 | 1.013 | 0.006 | 0.813 | 1.096 | 0.104 |
| S8 | 2000 | 0.955 | 1.082 | 0.082 | 0.985 | 1.042 | 0.015 |

A ratio closer to 1 than the spread of its scenario is inside the noise. The p99 columns are the wide ones (S1 at 10000 reaches 5.2 in one pair); the gates are on p50, and p99 is context.

## Timing overhead

`compare.sh --overhead 5eec212`: S1 at 10000, 10 repetitions, `Engine::setTimingEnabled(false)` against `true`.

| timing off p50 (µs) | timing on p50 (µs) | ratio p50 | pairs p50 | ratio p99 |
|---|---|---|---|---|
| 753.6 | 751.1 | 0.997 | 0.981 to 1.017 (IQR 0.013) | 1.013 |

The ratio is inside the noise of the same scenario (IQR 0.028 in the A/A run): the overhead of timing is not measurable at this size. The raw summary is `5eec212-overhead-S1-10000.json`.

## Phase 1

The cost of declared access and the new dispatch against phase 0. Not a gate: the ratios are recorded, with no target.

- Command: `sh games/enxame/compare/compare.sh 5eec212 ca934ce`, A is phase 0 (`5eec212`) and B is the end of phase 1 (`ca934ce`), built in two worktrees (`oly build --release`), 10 repetitions each, alternating, same machine and method as above.
- The raw summaries are the `5eec212-ca934ce-<scenario>-<size>.json` files in this folder.

Ratios are B over A. Step times are the median over repetitions.

| scenario | size | A p50 (µs) | B p50 (µs) | ratio p50 | pairs p50 | ratio p99 | against the A/A noise of p50 |
|---|---|---|---|---|---|---|---|
| S1 | 1000 | 152.5 | 153.4 | 1.006 | 0.998 to 1.015 | 0.942 | inside |
| S1 | 10000 | 764.2 | 767.3 | 1.004 | 0.973 to 1.021 | 0.936 | inside |
| S1 | 100000 | 14390.5 | 14273.6 | 0.992 | 0.954 to 1.042 | 0.963 | inside |
| S2 | 50000 | 51.4 | 50.7 | 0.985 | 0.900 to 0.994 | 1.006 | outside, 0.9 points faster than the A/A minimum |
| S3 | 10000 | 951.6 | 967.0 | 1.016 | 0.999 to 1.033 | 0.985 | outside, 0.3 points slower than the A/A maximum |
| S5 | 2000 | 25.3 | 25.5 | 1.009 | 0.913 to 1.176 | 0.973 | inside |
| S6 | 1000 | 122.1 | 128.1 | 1.049 | 0.905 to 1.071 | 1.029 | outside, 3.6 points slower than the A/A maximum |
| S8 | 2000 | 2.45 | 2.50 | 1.019 | 0.668 to 1.411 | 1.017 | inside |

- **S5 world hash**: equal on both sides (`0x21c16d888746fd84`). S5 is the only scenario whose phase 0 run wrote a hash, so the summary marks the others `DIFFERENT`: the A side has none. Their phase 0 values are recorded as the `enxame.hash.*` tests of `games/enxame/tests`, which pass at `ca934ce`.
- Five of the eight p50 ratios are inside the A/A spread of phase 0. S6 leaves it, by 3.6 points (`propagateTransforms` runs in its own phase now, with its own flush); S2 and S3 leave it by 1 point or less. The p99 ratios are inside the wide p99 spread of every scenario.

## Phase 2a

The cost of the systems every scenario now runs against phase 0. Not a gate: the ratios are recorded, with no target.

- Command: `sh games/enxame/compare/compare.sh 5eec212 63dbe81`, A is phase 0 (`5eec212`) and B is the end of phase 2a (`63dbe81`), built in two worktrees (`oly build --release`), 10 repetitions each, alternating, same machine and method as above.
- What B runs that A does not, in every scenario: `moveCamera` (`camera2d`, in `Update`), `advanceWaves` (`waves`, in `UpdateBefore`, with the machine `waves`), `physics2d.integrate` (in `Physics`, its own phase and flush), and `fireRailgun` and `expireSlugs` (`railgun`, in `UpdateAfter`). S8 also runs `spawnWave` and `clearWave` restricted to a state of `waves` instead of `runWaves`, with the same spawns and destroys in the same steps.
- The raw summaries are the `5eec212-63dbe81-<scenario>-<size>.json` files in this folder.

Ratios are B over A. Step times are the median over repetitions.

| scenario | size | A p50 (µs) | B p50 (µs) | ratio p50 | pairs p50 | ratio p99 | against the A/A noise of p50 |
|---|---|---|---|---|---|---|---|
| S1 | 1000 | 147.7 | 148.9 | 1.008 | 0.989 to 1.023 | 0.964 | inside |
| S1 | 10000 | 783.0 | 806.3 | 1.030 | 0.967 to 1.242 | 1.378 | inside |
| S1 | 100000 | 14928.9 | 14425.5 | 0.966 | 0.927 to 1.006 | 1.088 | inside |
| S2 | 50000 | 51.9 | 51.6 | 0.994 | 0.986 to 0.999 | 0.999 | inside |
| S3 | 10000 | 979.0 | 1036.1 | 1.058 | 0.950 to 1.331 | 1.348 | outside, 4.5 points slower than the A/A maximum |
| S5 | 2000 | 26.9 | 25.2 | 0.936 | 0.737 to 1.038 | 0.951 | outside, 5.6 points faster than the A/A minimum |
| S6 | 1000 | 122.8 | 128.5 | 1.046 | 1.033 to 1.077 | 0.953 | outside, 3.3 points slower than the A/A maximum |
| S8 | 2000 | 2.32 | 2.72 | 1.168 | 1.090 to 1.194 | 1.017 | outside, 8.6 points slower than the A/A maximum |

- **World hash**: S5 is equal on both sides. The other summaries are marked `DIFFERENT` because phase 0 wrote a hash only for S5; their phase 0 values are the `enxame.hash.*` tests of `games/enxame/tests`, which pass at `63dbe81`.
- Four of the eight p50 ratios are inside the A/A spread. S8 runs 2.3 µs per step, of which the fixed costs B adds (the camera, the wave clock, one more flush for `Physics`) are a visible share. S5's pairs range from 0.737 to 1.038: its ratio below 1 is inside its own spread.

## Phase 2c

### S4 baseline

The cost of `Engine::save` and `Engine::restore`. Phase 0 cannot run S4, so this is a baseline with no ratio.

- Command: `sh games/enxame/compare/compare.sh --single 209a000 S4`, release build, 10 repetitions after a warm-up run. Each run builds S1's world at `<size>` and S2's at 50 000, runs each to the end of its warmup, saves it and restores it into a fresh `World` and `Engine` in the same process.
- The raw summaries are the `209a000-S4-<size>.json` files in this folder. Each value below is the median over repetitions.

| size | horde save (µs) | horde restore (µs) | horde bytes | factory save (µs) | factory restore (µs) | factory bytes |
|---|---|---|---|---|---|---|
| 1000 | 32.6 | 63.1 | 41079 | 4148.6 | 1756.8 | 2431112 |
| 10000 | 719.5 | 337.6 | 401079 | 4225.4 | 1288.7 | 2431112 |
| 100000 | 6543.2 | 4210.5 | 4001079 | 3791.6 | 528.2 | 2431112 |

- The factory world is S2's at 50 000 in every row, so its bytes do not change with the size. Its time columns still differ between rows (its restore falls from 1.8 ms to 0.5 ms), so they are not a function of the size; the cause was not investigated.

### Cost of phase 2c on the other scenarios

Not a gate: the ratios are recorded, with no target. A is phase 0 (`5eec212`) and B is `209a000`, the end of the code of phase 2c.

- Command: `sh games/enxame/compare/compare.sh 5eec212 209a000`, same method as phase 2a. S4 is listed by B only and is not compared.
- What B runs that A does not, besides what phase 2a added: the systems of `RebuildDerived` (`rebuildHierarchy`, and in the scenarios that use them `rebuildMap`, `rebuildFlowField` and `rebuildBelts`), once, in the first frame.
- The raw summaries are the `5eec212-209a000-<scenario>-<size>.json` files in this folder.

| scenario | size | A p50 (µs) | B p50 (µs) | ratio p50 | pairs p50 | ratio p99 |
|---|---|---|---|---|---|---|
| S1 | 1000 | 154.1 | 153.3 | 0.995 | 0.892 to 1.908 | 0.837 |
| S1 | 10000 | 836.9 | 861.5 | 1.029 | 0.887 to 1.372 | 1.035 |
| S1 | 100000 | 15150.9 | 15264.9 | 1.008 | 0.931 to 1.145 | 1.051 |
| S2 | 50000 | 51.9 | 51.6 | 0.996 | 0.989 to 1.009 | 1.017 |
| S3 | 10000 | 967.2 | 994.9 | 1.029 | 0.909 to 1.127 | 1.210 |
| S5 | 2000 | 26.6 | 25.6 | 0.963 | 0.700 to 1.312 | 1.006 |
| S6 | 1000 | 124.1 | 130.2 | 1.050 | 1.019 to 1.074 | 0.969 |
| S8 | 2000 | 2.53 | 2.85 | 1.127 | 1.048 to 1.185 | 0.982 |

- **World hash**: S5 is equal on both sides; the others are marked `DIFFERENT` because phase 0 wrote a hash only for S5. Their phase 0 values are the `enxame.hash.*` tests, which pass at `209a000`.
- The A/A noise was not measured again for this run. Against the phase 2a ratios above, the p50 ratios move by at most 4.2 points (S1 at 100000, from 0.966 to 1.008) and S8 moves from 1.168 to 1.127; with no A/A spread for this run, none of these moves is called a change.

## Phase 3 (partial)

- Command: `ENXAME_THREADS=8 sh games/enxame/compare/compare.sh 5eec212 0453afc`, A is phase 0 (`5eec212`) and B is the commit that fixed `ParallelBlockRows` (`0453afc`), 10 repetitions each, alternating. The builds ran under 4 CPUs and the runs under 8 (`.superpowers/cpu-measure.yaml`); B runs with `--threads 8`, A has no such option. The summaries are the `5eec212-0453afc-threads8-<scenario>-<size>.json` files.
- Block size: S1 at 100 000 enemies on 8 threads, median `step.p50` over 5 runs: 256 rows 4.12 ms, 1024 rows 4.06 ms, 4096 rows 4.31 ms; `ParallelBlockRows` is 1024.
- **Row 2: S1 at 100 000, p50 ratio 0.287 (pairs 0.272 to 0.309) ≤ 0.35.** A p50 14 445 543 ns, B p50 4 142 706 ns, ratio p99 0.329. The gate is on p50, not p99 (spec §3); p99 and the absolute p50 are recorded, not gated.

| scenario | size | ratio p50 | pairs p50 | ratio p99 |
|---|---|---|---|---|
| S1 | 1000 | 2.244 | 2.110 to 2.520 | 1.712 |
| S1 | 10000 | 0.816 | 0.776 to 0.826 | 0.718 |
| S1 | 100000 | 0.287 | 0.272 to 0.309 | 0.329 |
| S2 | 50000 | 1.006 | 1.003 to 1.012 | 1.077 |
| S3 | 10000 | 0.882 | 0.834 to 0.983 | 0.760 |
| S5 | 2000 | 4.957 | 4.444 to 5.106 | 1.018 |
| S6 | 1000 | 1.974 | 1.960 to 2.005 | 1.798 |
| S8 | 2000 | 1.121 | 1.069 to 1.190 | 1.114 |

- The small runs (S1 at 1000, S5, S6) are slower on 8 threads than A on one.
- **World hash**: S5 is equal on both sides; the others are marked `DIFFERENT` because phase 0 wrote a hash only for S5. Their phase 0 values are the `enxame.hash.*` tests, which pass at 1, 8 and 16 threads.
- **Not recorded**: the same comparison on one thread and the S1 curve at 1, 2, 4 and 8 threads were not run; the plan's Task 8 steps 5 and 6 stay open.
- **Row 3: S5's `World` hash after 10 000 steps is `0x21c16d888746fd84` on `native` on 1 and 8 threads (`enxame.hash.S5`, `enxame.hash.S5_threads8`) and on `web` in Node on one thread (`enxame.web.hash.S5`, run by `sh games/enxame/web/s5.sh`).**
- The web hash was equal to the native one at the first run in which `main` executed, so there was no divergence to fix. Two build problems came first and were fixed in `117e10b`: `capi` was missing from `DEPENDS`, and `oly_add_game` exports `_malloc,_free` without `_main`, so the target overrides `-sEXPORTED_FUNCTIONS=_main,_malloc,_free`.

## Phase 3 (change detection)

- Command: `ENXAME_THREADS=8 sh games/enxame/compare/compare.sh 5eec212 fdab255`, A is phase 0 (`5eec212`) and B is the merge commit after `propagateTransforms` became incremental (`fdab255`), 10 repetitions each, alternating. The build ran under 4 CPUs and 5 GB and the runs under 8 CPUs, through `ENXAME_BUILD_COMPOSE_FILE` and `ENXAME_RUN_COMPOSE_FILE`; B runs with `--threads 8`, A has no such option.
- **Row 2: S1 at 100 000, p50 ratio 0.309 (pairs 0.294 to 0.336) ≤ 0.35.** A p50 13 927 816 ns, B p50 4 304 364 ns, ratio p99 0.315. Plan 3a measured 0.287; the 0.022 difference is inside the pair spread of both runs. The gate is on p50; p99 and the absolute p50 are recorded, not gated. `propagateTransforms`' own time was not measured separately.
- **Row 11**: `Changed<T>` skips unchanged tables (`ecs.change_detection`), and `propagateTransforms` recomputes only what changed, equal to a full recompute (`essentials2d.transforms`, `essentials3d.transforms`).
- Hashes: `enxame.hash.*`, `enxame.save.*`, `enxame.waves.*` and `enxame.replay_determinism` pass unchanged on 1 and 8 threads (`games/enxame` suite, 51 of 51).

| scenario | size | ratio p50 | pairs p50 | ratio p99 |
|---|---|---|---|---|
| S1 | 1000 | 2.281 | 2.224 to 2.640 | 2.121 |
| S1 | 10000 | 0.813 | 0.763 to 0.865 | 0.803 |
| S1 | 100000 | 0.309 | 0.294 to 0.336 | 0.315 |
| S2 | 50000 | 2.714 | 2.695 to 2.722 | 2.001 |
| S3 | 10000 | 0.956 | 0.923 to 1.013 | 0.990 |
| S5 | 2000 | 5.175 | 5.077 to 5.317 | 1.087 |
| S6 | 1000 | 2.216 | 2.155 to 2.233 | 1.911 |
| S8 | 2000 | 0.688 | 0.604 to 0.701 | 1.133 |

- The small runs (S1 at 1000, S2, S5, S6) are slower on 8 threads than A on one, as in phase 3 (partial); not gated.
- **World hash**: S5 is equal on both sides; the others are marked `DIFFERENT` because phase 0 wrote a hash only for S5.

## Phase 4 (archetype removal)

### S8w

S8 repeats the same modifier combinations every wave, so its archetypes stop growing at 257. S8w is the scenario that keeps growing: a pool of 64 tags, a window of 8 tags that moves by 1 tag per wave, probability 0.5 per tag, 2000 enemies per wave, 60 steps per wave, 3000 steps (50 waves), seed 8. Wave `w` draws from the tags `w` to `w + 7`, so every combination that holds tag `w + 7` is new. The tags are outside the schema, so S8w is never saved. Run it with `--scenario S8w --size 2000`. Its record has the same per-wave `archetypes`, `liveEntities`, `columnBytes` and `residentBytes` as S8.

#### Baseline, before archetype removal

Commit `e883c9c`, the commit that added S8w and changed no engine file. Release build, frozen run length (3000 steps, 50 waves), one repetition: the per-wave record is deterministic in archetypes and column bytes, so one run is enough for them. The record is `e883c9c-S8w-2000.json`.

| wave | archetypes | column bytes | resident bytes |
|---|---|---|---|
| 1 | 257 | 589824 | 7090176 |
| 6 | 897 | 2064384 | 9957376 |
| 11 | 1536 | 3536640 | 12824576 |
| 16 | 2176 | 5011200 | 15753216 |
| 21 | 2816 | 6485760 | 18579456 |
| 26 | 3455 | 7958016 | 21176320 |
| 31 | 4096 | 9434880 | 23777280 |
| 36 | 4735 | 10907136 | 27181056 |
| 41 | 5375 | 12381696 | 29872128 |
| 46 | 6015 | 13856256 | 32555008 |
| 50 | 6527 | 15035904 | 34656256 |

The maximum of waves 26 to 50 is above the maximum of waves 1 to 25 for both measures: archetypes 6527 against 3328, column bytes 15035904 against 7665408. S8w grows about 128 archetypes per wave, so it proves row 14.

#### Row 14: with archetype removal

Commit `fdb2fb6`, release build, frozen run length (3000 steps, 50 waves), one repetition each, with the default K (`EngineConfig::archetypeIdleCollections = 60`) and with `--archetype-idle 0`, which never removes. The harness binary ran directly: `--headless --scenario S8w --size 2000 --steps 3000 --commit fdb2fb6 --out <file>`, plus `--archetype-idle 0` for the second run. The records are `fdb2fb6-S8w-2000.json` and `fdb2fb6-S8w-2000-idle0.json`.

| wave | archetypes, K = 60 | column bytes, K = 60 | removals, K = 60 | archetypes, K = 0 | column bytes, K = 0 |
|---|---|---|---|---|---|
| 1 | 257 | 589824 | 0 | 257 | 589824 |
| 6 | 257 | 589824 | 641 | 897 | 2064384 |
| 11 | 257 | 589824 | 1280 | 1536 | 3536640 |
| 16 | 257 | 589824 | 1920 | 2176 | 5011200 |
| 21 | 256 | 587520 | 2561 | 2816 | 6485760 |
| 26 | 256 | 587520 | 3200 | 3455 | 7958016 |
| 31 | 257 | 589824 | 3840 | 4096 | 9434880 |
| 36 | 257 | 589824 | 4479 | 4735 | 10907136 |
| 41 | 257 | 589824 | 5119 | 5375 | 12381696 |
| 46 | 257 | 589824 | 5759 | 6015 | 13856256 |
| 50 | 257 | 589824 | 6271 | 6527 | 15035904 |

- **Row 14: with removal, the maximum of waves 26 to 50 is at most the maximum of waves 1 to 25:** archetypes 257 against 257, column bytes 589824 against 589824. Without removal, the later maximum is above the earlier one: archetypes 6527 against 3328, column bytes 15035904 against 7665408, the same values as the baseline.
- Each wave leaves about 128 archetypes empty, and the `World` removes them 60 steps later. The ids are reused, so `archetypes_` does not grow either.
- Resident bytes, first and last wave: S8w 7143424 to 8916992 with removal and 7135232 to 35024896 without; S8 7233536 to 8101888 with removal and 7127040 to 8032256 without. Removal turns S8w's slope from about 570 KB per wave to about 36 KB per wave. S8's slope does not change: its archetypes refill every wave; the run removes 9 archetypes, each empty for 60 steps.
- Step time of the same runs, p50: S8w 2062 ns with removal, 33821 ns without; S8 1698 ns in both. Without removal, the queries of S8w visit thousands of empty tables every step. These are one run each, in one session; they are context, not a gate.

#### S3 does not churn

S3 at the default K, frozen run length, commit `fdb2fb6`: `measures.archetypeRemovals` is `{ "total": 0, "afterSettling": 0 }`. Its status toggles move entities between archetypes that never stay empty for 60 steps.

#### Cost on the other scenarios

- Command: `ENXAME_THREADS=8 sh games/enxame/compare/compare.sh 5eec212 fdb2fb6`, A is phase 0 (`5eec212`) and B is the commit with removal and its measurements (`fdb2fb6`), 10 repetitions each, alternating. The build ran under 4 CPUs and 5 GB and the runs under 8 CPUs, through `ENXAME_BUILD_COMPOSE_FILE` and `ENXAME_RUN_COMPOSE_FILE`, as in phase 3; B runs with `--threads 8` and the default K. The summaries are the `5eec212-fdb2fb6-threads8-<scenario>-<size>.json` files.

| scenario | size | ratio p50, phase 4 | pairs p50 | ratio p50, phase 3 (change detection) |
|---|---|---|---|---|
| S1 | 1000 | 2.291 | 2.209 to 2.463 | 2.281 |
| S1 | 10000 | 0.822 | 0.767 to 0.865 | 0.813 |
| S1 | 100000 | 0.305 | 0.293 to 0.316 | 0.309 |
| S2 | 50000 | 2.692 | 2.672 to 2.762 | 2.714 |
| S3 | 10000 | 0.883 | 0.842 to 0.960 | 0.956 |
| S5 | 2000 | 5.213 | 4.999 to 5.285 | 5.175 |
| S6 | 1000 | 2.237 | 2.173 to 2.245 | 2.216 |
| S8 | 2000 | 0.691 | 0.646 to 0.700 | 0.688 |

- Not gated. Every phase 4 ratio is within 0.08 of phase 3's; the largest move, S3 from 0.956 to 0.883, is inside phase 3's pair spread (0.923 to 1.013 is the phase 3 range; 0.842 to 0.960 this one), so no cost of the collection shows in S1 or S3.
- `summarize.py` did not read a scenario with a letter (`S8w`): its run names and its order now accept one, and S8w is listed as run by B only.

#### Hashes

`enxame.hash.*`, `enxame.waves.S8_*` and `enxame.save.*` pass with their phase 3 values at the default K, on 1 and 8 threads. No hash changed, so row 3 keeps its value and the web run was not repeated.

## S7 (streaming)

S7 is runnable since phase 5; its baseline is below and its ratios are in [Phase 5](#phase-5-assets). Its workload is frozen since `5b9609f`, which raised the chunk weight.

- **Shape**: seed 7, size 10 000 (S1's horde, map and parameters, which never read the chunks), headless. The camera walks the closed square (256, 256), (1792, 256), (1792, 1792), (256, 1792) of a 2048 x 2048 map at 4 tiles per step: 1536 steps per lap. The chunk set is the 7 x 7 square (radius 3) around the camera's chunk of 32 x 32 tiles.
- **Run**: `{0, 4608}`, three laps in one process. The resident segment is lap 1: every chunk within the radius of any point of the path is loaded before the clock starts and none is released. The streaming segment is laps 2 and 3, from a store with no chunk, with the radius releasing chunks.
- **Files**: `enxame --write-assets <folder>` writes 16 region files (`r.<rx>.<ry>.region`, 16 x 16 chunks each), `enxame.tileset` and `enxame.atlas`; the build runs it once into `<executable folder>/assets`, which `--assets <folder>` overrides. The region files hold the map the seed draws, at 2048 x 2048.
- **Records** (`measures` of the JSON): `chunkSource`, `"assets"` (the asset server, the default) or `"naive"` (`--naive-chunks`); `segments.resident` and `segments.streaming` with step `p50`, `p99` and `max` in nanoseconds; for the streaming segment, `residentBytesAfterLap` and `liveChunksAfterLap` (one value after each lap; a run that stops short of two laps adds one at its end); and `ratio`, `streaming.max / resident.p99`.
- **Baseline loader**: the chunk system reads each new chunk's index entry and payload with `fseek` and `fread` inside its step, so the first streaming step shows the spike.
- **Chunk sources**: by default S7 streams through the asset server (Task 12 of phase 5): a system loads the new chunks of the radius as assets, read and decoded on a loader thread, and releases those that left; the run keeps a lease on the tileset. `--naive-chunks` runs the baseline loader above. At the end of the resident segment, outside the clock, both drop every chunk (the asset run releases every lease and runs one apply point, which frees them), so the first streaming step loads its 7 x 7 chunks from an empty set in both. The hash is the same with either source.

### Baseline with the naive loader

- Command: `sh games/enxame/compare/compare.sh --single 5b9609f S7`, and the same with `ENXAME_THREADS=8`, 10 repetitions each after a warm-up run, commit `5b9609f`. The summaries are `5b9609f-S7-10000.json` and `5b9609f-threads8-S7-10000.json`; the build and the runs used the default CPU quota.
- **Chunk weight.** Decoding a chunk also builds its openness lookup: per tile, the count of unblocked tiles within a Chebyshev radius of 16 tiles, clipped to the chunk (`S7OpennessRadius`, `ChunkData::openness`, 1024 `uint16_t`, derived and never stored, so the region files and their layout did not change). The cost sits in `decodeChunk`, so any loader pays it, on whichever thread it runs.
- **Rejected first weight.** At `b570665` a chunk decode was a copy of about 8 KiB. The naive `ratio` median was 2.759 (default threads, range 1.504 to 10.766) and 2.090 (8 threads, range 1.577 to 19.280), the same as the no-spike floor: `resident.max / resident.p99` of the resident segment alone had a median of about 2.2. The spike sat inside the step jitter and measured nothing, so the weight was raised (design §8).

| | default threads | 8 threads |
|---|---|---|
| `ratio`, median of 10 | 6.892 | 15.408 |
| `ratio`, range | 3.507 to 7.908 | 10.609 to 16.464 |
| `resident.max / resident.p99` of the resident segment, range (no load in it) | 1.57 to 3.76 | 1.49 to 2.40 |
| resident step p50, p99, max (ns), medians | 746354, 2099970, 5914783 | 678584, 866276, 1685630 |
| streaming step p50, p99, max (ns), medians | 776454, 3244555, 13857788 | 736950, 2542751, 13227544 |
| `residentBytesAfterLap`, median, lap 1 and lap 2 | 29530112, 29931520 | 28661760, 28803072 |
| growth of `residentBytesAfterLap` from lap 1 to lap 2, range | 0.50 % to 1.80 % | 0.26 % to 1.77 % |
| `liveChunksAfterLap` | 49 and 49, every repetition | 49 and 49, every repetition |

- `residentBytesAfterLap` is the process's resident set (about 29 MB), not the chunk bytes.
- **Bounds for the asset run** (Task 13): `ratio` median of 10 repetitions at most 4.5; `liveChunksAfterLap` equal after both laps; `residentBytesAfterLap` of lap 2 within 5 % of lap 1.
  - 4.5 is above the largest no-spike value measured (3.76, the resident segment's `max / p99` on default threads), so a run whose loads cost nothing does not fail on noise, and well below the naive medians (6.892 and 15.408), so a loader that still blocks the step does.
  - The naive default-thread range reaches down to 3.507, below 4.5: a single repetition is not a gate, the median of the 10 is. The bound is not loosened later.
  - 5 % stands above the measured naive growth (at most 1.80 %) and the count test is exact.

## Phase 5 (assets)

### S7 through the asset server

- Command: `sh games/enxame/compare/compare.sh --single 1c201ea S7`, then the same with `ENXAME_THREADS=8` and with `ENXAME_THREADS=1`, 10 repetitions each after a warm-up run, one run at a time, release build, default CPU quota. `1c201ea` is the end of the code of phase 5. The summaries are `1c201ea-S7-10000.json`, `1c201ea-threads8-S7-10000.json` and `1c201ea-threads1-S7-10000.json`; every run's `chunkSource` is `"assets"`.
- Naive runs of the same session: the same binary with `--naive-chunks`, on the machine's cores and on 8 threads (`ENXAME_THREADS="0 --naive-chunks"` and `ENXAME_THREADS="8 --naive-chunks"`, which `inside.sh` passes on unquoted). The summaries are `1c201ea-naive-S7-10000.json` and `1c201ea-naive-threads8-S7-10000.json`. The session was noisier than the baseline's: the naive resident p99 on the machine's cores was 3721655 ns against 2099970 ns at `5b9609f`.
- **Row 10, no step spike: the `ratio` median of 10 is 3.467 on the machine's cores, 4.065 on 8 threads and 3.049 on one thread, each at most 4.5. On the machine's cores the pass is not evidence that the spike is gone: the worst streaming step is no lower than naive's and the ratio passes because the resident p99 is higher (see below). The spike is shown gone on 8 threads and one thread only.**
- **Row 10, stable memory: `liveChunksAfterLap` is 49 and 49 in every repetition, and `residentBytesAfterLap` grows from lap 1 to lap 2 by 3.02 % to 3.60 % (machine's cores), 3.54 % to 4.07 % (8 threads) and 3.26 % to 3.51 % (one thread), each within 5 %.**

| | assets, machine's cores | naive, machine's cores | assets, 8 threads | naive, 8 threads | assets, one thread |
|---|---|---|---|---|---|
| `ratio`, median of 10 | 3.467 | 6.130 | 4.065 | 8.349 | 3.049 |
| `ratio`, range | 0.683 to 8.082 | 1.852 to 15.898 | 1.606 to 12.067 | 3.078 to 31.410 | 1.630 to 8.757 |
| resident step p50, p99, max (ns), medians | 841224, 6302025, 16323305 | 778596, 3721655, 13137786 | 704544, 1307679, 4048571 | 756666, 4039938, 14679025 | 899011, 1332366, 2217846 |
| streaming step p50, p99, max (ns), medians | 914433, 6021220, 22031508 | 857648, 7130595, 20221573 | 785605, 1616494, 6561893 | 848863, 11324991, 24842094 | 1213410, 2215476, 5394213 |
| `residentBytesAfterLap`, median, lap 1 and lap 2 | 29415424, 30343168 | 29589504, 29925376 | 29401088, 30482432 | 28801024, 29009920 | 28446720, 29423616 |
| growth from lap 1 to lap 2, range | 3.02 % to 3.60 % | 0.22 % to 1.96 % | 3.54 % to 4.07 % | 0.23 % to 1.27 % | 3.26 % to 3.51 % |
| `resident.max / resident.p99`, range | 1.91 to 5.10 | 1.73 to 4.73 | 1.85 to 6.41 | 1.60 to 6.64 | 1.28 to 6.23 |

- On 8 threads the worst streaming step fell from 24.8 ms (naive) to 6.6 ms, the median over repetitions; the asset run's resident p99 was lower too (1.3 ms against 4.0 ms), so the ratio understates the drop. On the machine's cores it did not: the asset run's worst streaming step, 22.0 ms, is no lower than the naive run's, 20.2 ms, and its ratio passes because its resident p99 is higher (6.3 ms against 3.7 ms). Twelve job threads and the loader thread share 12 cores there, and the session's noise is of the same size; the cause was not isolated.
- On one thread the streaming segment's p50 is 35 % above the resident segment's (1213410 ns against 899011 ns): the chunk system and the apply point cost something every step the camera crosses a chunk row, even with the decode on the loader thread.
- The asset run grows about 1 MB from lap 1 to lap 2, three to four times the naive run's growth, and within the 5 % bound. Its live chunk count does not grow, so the growth is not chunks kept alive; the cause (allocator arenas of the loader thread, the server's own tables) was not measured.
- The world hash, `0xdd7a170a32c81bee`, is equal in every run of both sources.

### Cost on the other scenarios

Not gated (design §6.7): the ratios are recorded, with no target. A is phase 4 (`c1f6100`) and B is `1c201ea`, 10 repetitions each, alternating, release build, default CPU quota.

- Machine's cores (12): `sh games/enxame/compare/compare.sh c1f6100 1c201ea`. The summaries are the `c1f6100-1c201ea-<scenario>-<size>.json` files.
- 8 threads: `ENXAME_THREADS=8 sh games/enxame/compare/compare.sh c1f6100 1c201ea`, with `inside.sh` edited for the run so that A takes `--threads 8` too; unedited, only B takes it, and the ratio would compare 12 threads with 8. The summaries are the `c1f6100-1c201ea-threads8-<scenario>-<size>.json` files.

| scenario | size | ratio p50, cores | pairs p50 | ratio p99 | ratio p50, 8 threads | pairs p50 | ratio p99 |
|---|---|---|---|---|---|---|---|
| S1 | 1000 | 1.018 | 0.996 to 1.146 | 1.526 | 1.041 | 0.875 to 1.221 | 0.986 |
| S1 | 10000 | 0.899 | 0.750 to 1.126 | 0.767 | 1.011 | 0.814 to 1.133 | 1.069 |
| S1 | 100000 | 1.029 | 0.908 to 1.204 | 1.020 | 1.163 | 0.912 to 1.405 | 1.041 |
| S2 | 50000 | 1.004 | 0.824 to 1.069 | 1.015 | 1.029 | 0.933 to 1.150 | 1.079 |
| S3 | 10000 | 1.025 | 0.945 to 1.101 | 1.047 | 0.996 | 0.895 to 1.231 | 1.238 |
| S4 | 1000 | 0.997 | 0.908 to 1.057 | 1.212 | 0.996 | 0.878 to 1.275 | 1.359 |
| S4 | 10000 | 0.955 | 0.875 to 1.042 | 0.878 | 1.045 | 0.884 to 2.406 | 0.885 |
| S4 | 100000 | 0.970 | 0.576 to 1.267 | 0.916 | 1.026 | 0.821 to 1.210 | 0.895 |
| S5 | 2000 | 1.000 | 0.940 to 1.059 | 0.830 | 1.096 | 0.831 to 1.559 | 1.074 |
| S6 | 1000 | 0.996 | 0.919 to 1.061 | 0.888 | 0.997 | 0.930 to 1.063 | 1.057 |
| S8 | 2000 | 1.006 | 0.994 to 1.012 | 1.004 | 1.025 | 0.978 to 1.048 | 1.002 |
| S8w | 2000 | 1.005 | 0.990 to 1.040 | 1.006 | 1.010 | 0.990 to 1.105 | 1.011 |

- On the machine's cores every p50 ratio is between 0.899 and 1.029.
- On 8 threads every p50 ratio but two is between 0.996 and 1.045. S5 reads 1.096 and S1 at 100000 reads 1.163, with pairs on both sides of 1 (0.831 to 1.559 and 0.912 to 1.405); on the machine's cores the same two read 1.000 and 1.029. The A/A noise was not measured again in this session, so neither is called a change, nor ruled out.

## Phase 6a (extraction and pipeline)

### Overlap

- Command: `ENXAME_RUN_ARGUMENTS="--render-workload --pipelined" sh games/enxame/compare/compare.sh --single ba06756 S1`, then the same with `--render-workload` alone, 10 repetitions each after a warm-up run, release build, timing on (the harness default), on the machine's cores (12 job threads), the runs under 8 CPUs (`.superpowers/cpu-measure.yaml`). `ba06756` was the end of the code of phase 6a when these were measured; `2c2e09c` changed the interpolation the launched steps read and the waits of the between-frame calls afterwards, and the runs were not repeated. The summaries are `ba06756-pipelined-S1-100000.json` and `ba06756-sequential-S1-100000.json`.
- **Row 15, overlap: in every pipelined repetition at 100 000, 599 of the 600 measured frames overlap: the render phases of frame k intersect the steps that frame k + 1 joins. The one that does not is the last frame, which no measured frame follows.** The sequential runs report 0. S1 at 1000 and 10000 overlap the same way.
- The frame period is the time from one `frame` call to the next; the headless loop has no vsync. Its ratio is recorded, with no target (rule 4).

| median of 10 (ns) | pipelined | sequential | ratio |
|---|---|---|---|
| period p50 | 4883160 | 5745863 | 0.850 |
| period p99 | 23149957 | 18914898 | 1.224 |
| extraction p50 | 176480 | 195575 | |
| render phases p50 | 588748 | 509790 | |

- The p99 period is higher pipelined; its cause was not measured.
- The extraction (the sprite snapshot of 100 000 entities) costs about 0.18 ms per frame, on the frame thread.

### Cost against phase 0

- Command: `ENXAME_SCENARIOS=S1 sh games/enxame/compare/compare.sh 5eec212 ba06756`, A is phase 0 and B is `ba06756` with the pipeline off and no render workload, 10 repetitions each, alternating, release build; the build ran under 4 CPUs and the runs under 8. `ENXAME_SCENARIOS` keeps only the named scenarios of a compare. B runs on the machine's cores (12 job threads). The summaries are the `5eec212-ba06756-S1-<size>.json` files.

| scenario | size | ratio p50, cores | pairs p50 | ratio p99 |
|---|---|---|---|---|
| S1 | 1000 | 2.712 | 1.745 to 3.236 | 12.069 |
| S1 | 10000 | 1.001 | 0.826 to 1.145 | 6.281 |
| S1 | 100000 | 0.428 | 0.300 to 0.506 | 1.009 |

- The ratio in force for S1 is on 8 threads (row 2, at most 0.35; 0.305 in phase 4); no earlier phase recorded S1 against phase 0 on the machine's cores, so these ratios are context. Twelve job threads ran under an 8-CPU quota, and the pairs are wide (IQR 0.120 at 100 000).
- **Not recorded: the same comparison on 8 threads.** Its run was stopped twice by the host running out of memory during the build.

### Hashes

**Row 3: S5's `World` hash is `0x21c16d888746fd84` with the pipeline off and on, on 1 and 8 threads (`enxame.hash.S5`, `S5_threads8`, `S5_pipelined`, `S5_pipelined_threads8`), and on `web` (`enxame.web.hash.S5`).** The per-step hash trace of S5 over 300 steps is equal with and without `--pipelined` (`enxame.hash_trace_pipelined`), and S1 with the render workload keeps its hash pipelined (`enxame.hash.S1_pipelined`, `S1_pipelined_threads8`).

## Phase 7a (the profiler)

### Timing off against `f255441`

- Command: `ENXAME_RUN_ARGUMENTS="--timing off" sh games/enxame/compare/compare.sh f255441 f692119`, A is the commit before phase 7a and B is `f692119`, release build, 10 repetitions each, alternating. The A/A noise was not measured again: the ratios are read against the table in [Noise](#noise).
- Timing off, B runs the same path as A plus one branch per phase and per step. Every world hash is equal.

| scenario | size | A p50 (µs) | B p50 (µs) | ratio p50 | pairs p50 | against the A/A noise of p50 |
|---|---|---|---|---|---|---|
| S1 | 1000 | 616.0 | 610.4 | 0.991 | 0.808 to 1.153 | inside |
| S1 | 10000 | 976.0 | 962.1 | 0.986 | 0.927 to 1.051 | inside |
| S1 | 100000 | 5373.3 | 5417.5 | 1.008 | 0.967 to 1.075 | inside |
| S2 | 50000 | 362.1 | 361.0 | 0.997 | 0.924 to 1.052 | inside |
| S3 | 10000 | 1342.0 | 1327.0 | 0.989 | 0.903 to 1.076 | inside |
| S4 | 1000 | 583.0 | 594.3 | 1.019 | 0.856 to 1.129 | no A/A row |
| S4 | 10000 | 986.8 | 974.6 | 0.988 | 0.730 to 1.249 | no A/A row |
| S4 | 100000 | 5216.2 | 5242.6 | 1.005 | 0.665 to 1.139 | no A/A row |
| S5 | 2000 | 308.4 | 306.2 | 0.993 | 0.963 to 1.066 | inside |
| S6 | 1000 | 491.0 | 486.5 | 0.991 | 0.961 to 1.060 | inside |
| S7 | 10000 | 1030.3 | 1036.8 | 1.006 | 0.896 to 1.249 | no A/A row |
| S8 | 2000 | 140.9 | 145.1 | 1.030 | 0.905 to 1.241 | inside |
| S8w | 2000 | 160.6 | 154.7 | 0.964 | 0.918 to 1.035 | no A/A row |

- "Inside" means the ratio p50 lies between the p50 minimum and maximum of the same scenario in the A/A table. The pairs of this run are wider than the A/A pairs of phase 0 (the session was noisier), so the check is on the ratio of the medians, as in the other phases.
- The ECS benchmarks (`ecs_bench_*`) were not run again: the phase changes `app` and adds a plugin, and no `ecs` code.

### Cost of the recorder

- Command: S1 at 100 000, `--threads 8 --pipelined`, with and without `--trace`, on the same release binary, run in turn (a plain run, then a traced one), 10 pairs after a warm-up run. `--trace` starts the profiler: timing is on in both, and the copy system, the ring and the trace file only in the traced one.

| step | plain (ns) | traced (ns) | ratio |
|---|---|---|---|
| p50 | 5038137 | 5102545 | 1.013 |
| p99 | 7339012 | 8732181 | 1.190 |

- **The ratio of the step p50 is 1.013, under the 2 % of the hypothesis.** The pairs of p50 range from 0.919 to 1.231; the p99 pairs range from 0.914 to 2.925, so the p99 ratio is context.
- **A first measurement gave 1.178.** It ran the two variants one after the other, 17 minutes apart (all plain repetitions, then all traced ones), through `compare.sh --single`, and its ratio grew with the size (1.060 at 1000, 1.084 at 10000), which a recorder of fixed cost does not do. The in-turn run above replaced it; the gap was the session, not the profiler.
- The ring holds 600 frames. For S1 each frame has 12 system slots of a step, 6 flushes of a step and 8 threads, so a step at its largest is 115 intervals; a frame outside its steps is 10. The capacity is `600 x (115 + 10) + 4 x 115 = 75460` intervals, 64 bytes each: 4 829 440 bytes (4.6 MiB), allocated once at the first copied frame. The 64 bytes come from the layout of `Interval`, not from a `sizeof` print.
- The trace of one run is 2.7 MB for the 600 frames (21 706 events).

### The trace

- The S1 trace has one lane per thread: `frames`, `frame`, `simulation` and `worker 1` to `worker 7`, with system and block spans on the seven worker lanes.
- With the pipeline on, 297 of the first 300 `step` marks overlap a `render` mark: the overlap of the section "Phase 6a", read in the trace file. That reading predates the review fix that moved the pipelined `step` marks from the `frames` lane to the `simulation` lane, where they no longer cross the `render` marks.
- **Not recorded: the trace opened in ui.perfetto.dev and the Profiler window on Windows.** Both are for the user to look at.

## Phase 7b (the distribution build)

### The packaged Enxame against the measurement build

- Command: `./spur dev sh games/enxame/tests/package_gate.sh linux` and `./spur windows sh games/enxame/tests/package_gate.sh windows` (Wine), 2026-12-21. The script builds `--release` and `oly package`, extracts the zip into `/tmp/Enxame jogo/` and runs both executables from `/` with 1 and 8 threads.
- Every scenario gave one `measures.worldHash` on the four runs (the `--release` executable and the packaged one, 1 and 8 threads), on Linux and under Wine. This is the hash of the roadmap's row 16 for the distribution build: leaving `inspector_imgui` and `profiler` out, the `-g` split and the host's changes do not move the simulation.

| scenario | size | steps |
|---|---|---|
| S1 | 1000 | 120 |
| S2 | 50000 | 120 |
| S3 | 10000 | 120 |
| S5 | 2000 | 10000 |
| S6 | 1000 | 120 |
| S7 | 10000 | 1700 |
| S8 | 2000 | 50 |
| S8w | 2000 | 100 |

- S8 runs 50 steps, not 120: the first wave is cleared at step 60, and from there the world is empty and its hash is `0xcbf29ce484222325`, which any two executables share. The gate fails if S8 gives that hash.
- S4 at 1000 restores both worlds like the saved ones in the package.
- `nm -C` on the symbols finds the game's own symbols and no `oly::inspector`, `oly::profiler` or `ImGui`.
- `--trace` exits with 64 and `this build has no profiler`. On Linux, `--frames 120` from `/` with `SDL_VIDEO_DRIVER=offscreen` exits 0 and `--frame-report` writes its file.
- `oly test` and `oly test --release` of the Enxame pass every `enxame.hash.*`, `enxame.run.*` and `enxame.save.*` test, so the hashes recorded in `game.cmake` are unchanged. `enxame.phase_order` (a `physics2d::Collision` flush the test does not list) fails in both builds and `enxame.railgun` aborts in `Debug`; both fail without the changes of this phase too.
- Not recorded: the window on a real GPU and on Windows from Explorer. Both are for the user to look at.

## Phase 7c (the prebuilt engine)

- Command: `./spur dev sh games/enxame/tests/engine_package_gate.sh linux build/engine-package` and `./spur windows sh games/enxame/tests/engine_package_gate.sh windows build/engine-package` (Wine), 2026-12-22. The script builds the game from the checkout and against the engine package, in `Debug` and in `Release`.
- Every scenario gave one `measures.worldHash` on the eight runs (engine from source and from the package, `Debug` and `Release`, 1 and 8 threads), and the same one on Linux and under Wine. S5 gives `0x21c16d888746fd84`, the hash recorded in the game's `CMakeLists.txt`.
- The scenarios, sizes and steps are those of [the packaged Enxame](#the-packaged-enxame-against-the-measurement-build). S4 at 1000 restores both worlds like the saved ones in every build, and S8 is not the empty world.
- Not measured: how long a game takes to build. The runs shared the machine with other builds.

## Limits

- Absolute numbers are context; compare ratios measured in the same session.
- Allocations count `operator new` only.
- One machine, one container: the noise above is this environment's.
