# Oly — phase 7a: the profiler — design

Date: 2026-12-16. Written on `feature/engine-AAA` at `f255441`, after phase 6 closed (6a, 6b-0 and 6b). First part of
roadmap phase 7 (`2026-11-24-aaa-roadmap-design.md`, called *the roadmap* below). Its gate is the profiler half of row 16
of the roadmap's acceptance matrix: the profiler shows time per system and per job. The other half (every scenario runs
in release) belongs to 7b (§9).

Marking as in the roadmap: **[user decision]**, **[author decision]**, **[fact]**, **[inference]**, **[hypothesis]**.

## 1. Intent

Oly measures where the time of a frame goes, and a developer sees it as a timeline instead of reading numbers. Since
phase 3, `Engine::setTimingEnabled(true)` records each system's thread, start and end (`SystemTiming`), the span each
thread spent on a system's parallel blocks (`BlockTiming`) and the bounds of the frame (`FrameTiming`)
(`engine/runtime/app/include/oly/app/timing.hpp`) **[fact]**. Today those records leave the engine only as numbers: the
Enxame's `--frame-report` and its headless JSON (`games/enxame/native/headless.cpp`) **[fact]**.

Phase 7a keeps the last N frames of those records and shows them in two places **[user decision]**:

- **Live**, in a panel of `inspector_imgui`, in the native window.
- **In a file**, a trace in the Chrome/Perfetto JSON format, opened at ui.perfetto.dev, from the window or from a headless
  scenario.

The question it answers: "why did this step take 12 ms?", "did the pool's threads wait on `combat`?", "does step N+1
really overlap the render of step N?".

## 2. Goals, non-goals, anti-goals

Goals:

- The engine keeps the timing records of **every** fixed step of a frame, not only the last one, and gives each flush a
  start and an end.
- A plugin `profiler` copies the records of each frame into a ring buffer of the last N frames and writes that buffer as a
  Perfetto trace.
- `inspector_imgui` draws the buffer as a timeline, one lane per thread, and can freeze it to inspect a slow frame.
- The Enxame writes a trace from a headless scenario (`--trace <file>`) and shows the panel in its window build.

Non-goals:

- Zones inside a system (`OLY_ZONE("name")`), memory or allocation tracking, GPU zones, sampling profilers. A later
  phase adds zones if the panel shows they are needed (§4).
- The panel on `web`; anything in the C API or the TS client (roadmap rule 2).
- A live connection to an external tool (Tracy, Perfetto's live mode).
- Event handlers and scheduled tasks: they stay untimed, as `setTimingEnabled` already says.

Anti-goals (the phase fails even if it works):

- A frame with timing **off** pays more than today: one branch per phase, no allocation, no copy.
- A frame with timing **on** allocates in steady state (after the first frames).
- A headless scenario changes its archetypes, memory, hash or step workload (roadmap rule 7).
- `profiler` knows a game, a dimension or `render2d` (roadmap rule 1; `CLAUDE.md`).

## 3. Constraints

- **[fact]** `systemTimings()` holds one entry per registered system; each `runPhase` overwrites the entries of its phase,
  so after a frame with three fixed steps only the third one is readable (`engine.hpp`, comment on `systemTimings`).
  The frames that catch up after a hitch, the ones worth inspecting, are the ones that run more than one step.
- **[fact]** With `EngineConfig::pipelined`, the simulation thread rewrites the live slots while the frame thread reads,
  so the accessors return copies made when a thread hands over (`Engine::publishTimings`, `engine.cpp:690`).
- **[fact]** `FlushTiming` has a duration only, no start, so it cannot be placed on a timeline.
- **[fact]** `maxStepsPerFrame` defaults to 5 (`engine.hpp:56`): the number of step records per frame is bounded.
- **[fact]** `inspector` (logic) and `inspector_imgui` (Dear ImGui panel, native, `PLUGINS inspector render2d`) are split
  (`plugins/inspector_imgui/native/CMakeLists.txt`). `inspector_imgui` builds its panel in its own `Panel` extraction
  phase, after `app::Extract`, and draws it in `Overlay`, after `Render`.
- **[fact]** The change lives in `app`, not in `table`, `archetype`, `query*`, `command_buffer` or `world`: the ECS
  reviewers are not required. It is public API, so `docs/` and `CHANGELOG.md` `## Unreleased` change with it.
- **[fact]** The roadmap's anti-goals hold: no 2D type in `app`; nothing in the engine names `games/`.

## 4. Approaches

**Where the timeline's data comes from.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | A `profiler` plugin copies the records the engine already makes into a ring buffer; the panel and the exporter read the buffer | the engine barely changes; only what the engine already measures is shown | **chosen [user decision]** |
| B | Zones in the engine (`OLY_ZONE`), a buffer per thread; systems, jobs and flushes become zones, and any code adds its own | free granularity; touches the jobs' hot path, a new public API, double the work | rejected for now: no measured need. A's buffer stores intervals per thread, so zones can feed it later without changing the panel or the exporter |
| C | Integrate Tracy | mature and live, but in a separate program, a new dependency, its own file format | rejected: the user wants the timeline inside the game |

**How the profiler gets every step of a frame** (the gap of §3).

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| 1 | The engine keeps one record per fixed step of the frame, published at the synchronization point as today; the plugin reads them on the frame thread | no lock; the timing accessors change (public API) | **chosen [user decision]** |
| 2 | `Engine::setTimingSink(callback)` called after each step, on the thread that ran it | the accessors stay; the plugin's buffer must be safe across threads, and the callback runs on the simulation thread in pipelined mode | rejected |

## 5. The design

### 5.1 The engine: the records of a frame

After a frame, the engine exposes the records of **each** fixed step that ran in it (pipeline off) or that the frame
joined (pipeline on), in order, plus the records of the frame's own phases (`Extract`, `Render` and the phases plugins
add to them). Per step: the step's index, its `SystemTiming` entries, the `BlockTiming` of each system that had parallel
blocks, and its `FlushTiming` entries.

- `FlushTiming` gains `startNanoseconds` and `endNanoseconds` on the `setTimingEnabled` clock, like `SystemTiming`
  **[author decision]**. `nanoseconds` stays.
- The storage is sized when registration closes or timing turns on, for `maxStepsPerFrame` steps: no allocation per
  frame with timing on, and none at all with timing off (§2 anti-goals).
- Pipelined: a step's records are published with the rest of its hand-over, as `publishTimings` does today.
- **A finished frame stays readable during the next one [author decision].** A reader inside frame k+1 cannot use the
  live slots: with the pipeline off the steps of k+1 overwrite them before the frame phases run, and with it on
  `publishTimings` overwrites the published copies at frame start (`engine.cpp:559`). So the engine keeps two frame
  records and swaps them when `frame()` returns: the *finished* record (frame k: its steps, its frame phases, its
  `FrameTiming`) is frozen and readable until the next swap, while frame k+1 writes the other one. Cost with timing on:
  the swap, no copy of the whole frame and no allocation. A hook at frame end was rejected: it would be a callback outside
  any phase, a new kind of extension point for one consumer.
- **Which thread ran a record.** `thread` 0 means the thread that called into the pool, which is the simulation thread in
  a step record with the pipeline on and the frame thread otherwise (`timing.hpp`). The split between step records and
  frame-phase records above is enough for a reader to tell the two apart, so `SystemTiming` and `BlockTiming` gain no
  thread identity field **[author decision]**.
- The exact accessors are the builder's (§10). Two constraints: `frameTiming()` keeps its meaning; the existing readers
  (`games/enxame/native/headless.cpp`, `plugins/inspector_imgui/native/tests/overlay.cpp`,
  `plugins/physics2d/native/bench/response.cpp`) keep their numbers. Whether `systemTimings()` keeps "the last step" or is
  replaced by the per-step view is decided by the builder; the Enxame's headless JSON must report the same fields as
  before, so the phase 0 comparison keeps working (roadmap rule 4).

### 5.2 The `profiler` plugin

`plugins/profiler/`, an engine plugin (`oly_add_engine_plugin`, `DEPENDS core app`) with no `.oly`, no 2D or 3D type and
no UI **[author decision]**. It builds wherever the engine builds, the WASM build included; it has no C API.

- **Install** turns timing on and registers one frame system, in the first frame phase, that once per frame on the frame
  thread copies the engine's finished frame record (§5.1) into a ring buffer of the last N frames. The profiler's own
  system therefore appears in its data, with its cost **[author decision]**.
- **Lanes** **[author decision]**: "frame" (thread 0 of frame-phase records), "simulation" (thread 0 of step records,
  pipeline on only; with it off this is the frame lane) and "worker k" for pool thread k ≥ 1. N is a plugin option, default
  600 (10 s at 60 Hz) **[author decision]**. The buffer is sized at install from N, `maxStepsPerFrame`, the system count
  and the thread count: copying a frame allocates nothing.
- **Freeze.** A call stops the copy without turning timing off, so a slow frame stays in the buffer while it is inspected;
  another call resumes. The panel uses it.
- **What the buffer holds**, per frame: the frame's bounds; per step its systems (name, phase, thread, start, end,
  blocks), the per-thread spans of their parallel blocks, and the flushes; the frame phases the same way. Names are the
  engine's `string_view`s, valid until the next `setTimingEnabled` (§3): the plugin owns timing, so nothing else may turn
  it off while it is installed (`OLY_ASSERT` or documented, the builder's call).
- **Export.** `writeTrace(path)` (or a stream overload) writes the buffer as Chrome trace event JSON: one process, one
  track per pool thread, a complete event (`"ph": "X"`) per system run, per thread's block span (child of its system) and
  per flush; the frame and its steps as events on their own track. Times in microseconds from the timing origin. The
  format is the one ui.perfetto.dev and `chrome://tracing` open.
- The plugin reads the engine through its public API only.

### 5.3 The panel in `inspector_imgui`

`inspector_imgui` gains a "Profiler" window and declares `PLUGINS profiler` **[author decision]**: the ImGui context
lives in `inspector_imgui`, and a separate `profiler_imgui` plugin would need to share it. A game with the inspector panel
therefore installs `profiler` and runs with timing on; the cost is recorded in gate 4.

The window shows:

- a strip of the last N frames as bars of their duration, with the 16.6 ms line, where a click selects a frame;
- the selected frame as a timeline over a **time window**, from the frame's start to its end plus a margin, not over the
  frame's own records: every record in the buffer that intersects the window is drawn. In pipelined mode the steps that
  ran beside frame k's render are filed under frame k+1, which joined them; drawing by time shows the overlap
  **[author decision]**. One lane per thread (§5.2), an interval per system run and per block span, the steps and the
  extraction and render bounds marked, zoom and pan;
- a hover tooltip with name, phase, duration and block count;
- a freeze button (§5.2) and a button that writes the buffer to a trace file next to the executable.

The panel is built in `Panel` from the buffer, never from the `World`.

### 5.4 The Enxame

- `profiler` goes on the **window** target's `PLUGINS` list only (`games/enxame/cmake/game.cmake`), not on the headless
  one **[author decision]**: the generated `setUpGame` installs every listed plugin, and on the headless list the
  profiler would turn timing on in `--timing off` runs (`S1_untimed`) and add its system to the headless JSON's
  `systems`, breaking the phase 0 comparison.
- Headless: `--trace <file>` installs `profiler` by hand after `setUpGame` and writes the trace at the end of the run.
  Without it the scenario runs exactly as before.
- Window build: the panel appears with `inspector_imgui`.

## 6. Documentation

- `docs/reference/plugins/profiler.md` (new) and the plugins index; `inspector-imgui.md` gains the panel.
- `docs/explanation/architecture/jobs.md`: the timeline paragraph points to the profiler.
- The C++ reference of `Engine` timing: the per-step records and `FlushTiming`'s new fields.
- `CHANGELOG.md` `## Unreleased`.
- `docs/reference/limits.md`: the "MSVC and macOS | 7" row becomes "MSVC | 7c"; macOS moves to *Not planned* with the
  reason (no Apple SDK in the Docker toolchain) **[user decision]**.

## 7. Gate

Run locally through `./spur`, except where said.

1. **Every step is recorded.** Tests in `app`, sequential and pipelined, with 1 and N threads: a frame that runs three
   fixed steps exposes three step records whose systems, blocks and flushes match what ran; each `FlushTiming` lies
   inside its phase; with timing off every record is empty.
2. **Timing off costs what it did.** The existing `app` and Enxame benchmarks with timing off show no change beyond
   noise, as a ratio against `f255441` side by side (roadmap rule 4). With timing on, a test with an allocation counter
   shows no allocation per frame after warm-up.
3. **The exporter.** A test writes the trace of a known engine and parses it back: valid JSON, every system run and block
   span present once, on the right thread, nested inside its system. By hand, once: the trace of S1 opens in
   ui.perfetto.dev with one lane per thread.
4. **Row 16, profiler half, in the Enxame.** S1 at 100 000 enemies, 8 threads, pipelined, headless, `--trace`: the trace
   shows each system and each job per thread, and the overlap of step N+1 with render N. The cost of the recorder is
   recorded as the ratio of S1's step p50 with `--trace` against `--timing on` without it **[hypothesis: under 2%]**.
   By hand on Windows: the window build shows the panel, a frame frozen, the trace written.
5. **Nothing headless moved.** Every `enxame.hash.*`, `enxame.save.*`, `enxame.streaming.*` and `enxame.waves.*` test
   passes unchanged; `essentials3d` stays green; the engine's test tasks pass, the WASM ones included.

## 8. Risks

| Risk | Effect | Owner |
|---|---|---|
| Step records in pipelined mode | a step published late or twice puts a wrong interval on the timeline | gate 1, pipelined cases |
| 100 000 entities with many blocks | the buffer grows with threads × systems × steps × N | sized at install; the memory is recorded in gate 4, and N is an option |
| The coarse clock on MinGW under Wine and on WASM | systems of 0 ns, overlapping bars | accepted, already documented in `timing.hpp` |
| Timing turned off by someone else | the buffer's names dangle | §5.2: the plugin owns timing |

## 9. Phase 7 after 7a

Decided in the same conversation, so 7b and 7c start from them **[user decision]**; each gets its own brainstorm, spec
and plan.

- **7b — distribution build.** A game task (name the builder's, e.g. `oly package`) builds a desktop game optimized, with
  `OLY_ASSERT` off and without symbols, and writes `dist/<game>-<version>-linux-x64/` and `-windows-x64/` with the
  executable, the shared libraries it loads (SDL3, when not static) and the game's assets in `assets/`, plus a `.zip` of
  each. The shaders are already in the binary (`plugins/render2d/native/CMakeLists.txt`). Symbols go to a separate file,
  outside the zip. The native host installs a crash handler (signals on Linux, an exception filter on Windows) that
  writes `crash-<date>.log` next to the game with the game's version, the engine's commit and the call stack. With
  asserts off, a contract violation may corrupt state without crashing: the log catches crashes, not violations.
  Gate: S1–S8 run in the distribution build with the same replay hash as the measurement build (row 16, release half);
  the packaged Enxame starts outside the repository, on Linux through `./spur` and on Windows by hand. Out: installer,
  signing, icon, stores, the web.
- **7c — MSVC.** A Windows game also builds with clang-cl against the MSVC headers and libraries, in Docker (xwin),
  checked by hand on Windows; 7b's package exists for it too. macOS is not planned for now.

## 10. Left to the builder

- The exact accessors of §5.1, the profiler's API and option names, the file split.
- Whether `profiler` refuses `setTimingEnabled(false)` while installed or only documents it.
- The panel's layout details beyond §5.3.
- The test cases, through the `add-test-case` skill.
