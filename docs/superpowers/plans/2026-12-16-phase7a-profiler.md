# Phase 7a: the profiler — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The engine keeps the timing records of every fixed step of a frame, a `profiler` plugin keeps the last N frames of them and writes a Perfetto trace, `inspector_imgui` draws them as a timeline, and the Enxame writes a trace from a headless scenario.

**Architecture:** `app` gains a `FrameRecord` (the steps, the frame phases and the bounds of one frame) and keeps three of them that rotate without copying: one finished and readable for a whole frame, one being written, one the simulation thread fills in pipelined mode. The `profiler` plugin copies the finished record once per frame, in its own extraction phase, into a ring of intervals per lane (thread), and exports that ring as Chrome trace event JSON. The panel in `inspector_imgui` reads the ring only.

**Tech Stack:** C++20, doctest, Dear ImGui (already in `inspector_imgui`), CMake `string(JSON)` for the Enxame trace check, `./spur` for every build and test.

**Spec:** `docs/superpowers/specs/2026-12-16-phase7a-profiler-design.md` (called *the spec* below). Roadmap: `docs/superpowers/specs/2026-11-24-aaa-roadmap-design.md`.

## Where this plan departs from the spec

The spec was written before these facts were checked. Each change keeps the spec's intent; tell the user about D1 and D2 when the plan is handed over.

- **D1 (spec §5.4).** The Enxame has one native target, `enxame`, and `--headless` is a mode of it, not a second target. `inspector_imgui` will declare `PLUGINS profiler`, and `oly_add_game` installs the transitive closure, so every headless run would install the profiler. So the profiler's `install` registers nothing and does not touch timing; `profiler::Plugin::start(options)` turns timing on and registers the copy system. `inspector_imgui` calls `start` only when a `native_host::Window` exists; the Enxame headless run calls it only with `--trace`. A run without either is the run of today.
- **D2 (spec §5.2).** Plugins are default-constructible (`installPlugin` static-asserts it), so the option N goes to `start(const Options&)`, not to the constructor.
- **D3 (spec §5.1, left to the builder).** `systemTimings()`, `flushTimings()` and `blockTimings()` keep their meaning (the last step and the frame phases, published copies in pipelined mode). The per-step view is the new `lastFrameRecord()`. `frameTiming()` returns `lastFrameRecord().frame()`.
- **D4.** The frame record holds the fixed-step phases and the frame's own phases (extraction and render). The rebuild phases run once at registration and are not part of any frame.
- **D5 (spec §5.2, sizing).** The ring is bounded in intervals, not only in frames: it holds `frames` frames of one step at their largest, and a frame with more steps evicts the oldest frames. The worst case of `frames × maxStepsPerFrame` full steps would cost ~35 MB at 40 systems × 8 threads, for frames that are rare.

## Global Constraints

- Toolchain only through `./spur` from Git Bash; no C++ compiler on the host.
- Timing **off**: one branch per phase, no allocation, no copy (spec §2 anti-goal 1). The new code paths run only under `if (timingEnabled_)` or `if constexpr (Timed)`.
- Timing **on**: no allocation per frame after warm-up, in the engine and in the profiler (spec §2 anti-goal 2).
- A headless scenario without `--trace` keeps its archetypes, memory, hash, step workload and JSON fields (roadmap rule 7, rule 4).
- `profiler` depends on `core app` only; it names no game, no dimension, no `render2d` (roadmap rule 1). It builds on `native` and `web`; no C API, no TS.
- `engine/` never depends on `plugins/`.
- Default N: `Options::frames = 600`. Default `maxStepsPerFrame` stays 5.
- Every public API change updates `docs/` and `CHANGELOG.md` `## Unreleased` in the same task (`docs/reference/contributor/docs-style.md`).
- New tests through the `add-test-case` skill. Code style: `docs/reference/contributor/code-style.md` and the `code-style` skill (blank lines separate steps; comments only for a reason, a measurement or a silent trap).
- `./spur format <files>` on every touched `.cpp`/`.hpp` before each commit.
- Commits end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Review Focus

1. **A frame that runs zero steps** (the first frame, a frame shorter than the fixed step): `lastFrameRecord().steps()` is empty and the frame phases are still recorded; the profiler copies a frame with no step and the panel draws it. Pinned in Task 2 and Task 4.
2. **`maxStepsPerFrame` steps in one frame** (a hitch): the record holds all of them without allocating, and the profiler evicts the oldest frames instead of overflowing. Pinned in Task 2 (5 steps) and Task 4 (eviction).
3. **Timing turned off or restarted by someone else while the profiler records**: the profiler's copy stops with `OLY_ASSERT` instead of reading dangling names. Pinned in Task 4 (death case).
4. **A system or phase name with a `"` or a `\`**: the trace stays valid JSON. Pinned in Task 5.
5. **A trace path that cannot be written** (missing folder, full disk): `writeTrace` returns false and the Enxame exits 1 with `cannot write <file>`, writing nothing half. Pinned in Task 5 and Task 7.

---

## File map

| File | Responsibility |
|---|---|
| `engine/runtime/app/include/oly/app/timing.hpp` | `FlushTiming` bounds; new `StepTiming` |
| `engine/runtime/app/include/oly/app/frame_record.hpp` (new) | `FrameRecord`: read view of one frame's records |
| `engine/runtime/app/src/frame_record.cpp` (new) | its accessors |
| `engine/runtime/app/include/oly/app/engine.hpp`, `src/engine.cpp` | the three records, their rotation, `lastFrameRecord()`, `pipelined()` |
| `engine/runtime/app/tests/timing.cpp`, `tests/pipeline.cpp`, new `tests/frame_record.cpp` | gate 1 and the allocation half of gate 2 |
| `plugins/profiler/native/` (new) | the plugin: `include/oly/profiler/plugin.hpp`, `src/plugin.cpp` (start, copy, ring), `src/trace.cpp` (export), `tests/` |
| `plugins/CMakeLists.txt` | adds `profiler/native` outside the `EMSCRIPTEN` and native-host guards |
| `plugins/inspector_imgui/native/src/profiler_panel.{hpp,cpp}` (new) | the Profiler window |
| `plugins/inspector_imgui/native/src/frontend.{hpp,cpp}`, `src/plugin.cpp`, `CMakeLists.txt`, `tests/overlay.cpp` | wiring, input routing, `PLUGINS profiler` |
| `games/enxame/native/command_line.{hpp,cpp}`, `headless.cpp`, `cmake/game.cmake`, `tests/check_trace.cmake` (new) | `--trace` |
| docs (per task) | `docs/reference/cpp/engine-and-systems.md`, `docs/reference/plugins/profiler.md` (new), `docs/reference/plugins/README.md`, `docs/README.md`, `docs/reference/plugins/inspector-imgui.md`, `docs/explanation/architecture/jobs.md`, `docs/reference/glossary.md`, `docs/reference/limits.md`, `CHANGELOG.md` |

---

### Task 1: `FlushTiming` gets its bounds

**Files:**
- Modify: `engine/runtime/app/include/oly/app/timing.hpp`, `engine/runtime/app/src/engine.cpp`
- Test: `engine/runtime/app/tests/timing.cpp`
- Docs: `docs/reference/cpp/engine-and-systems.md` (the `FlushTiming` paragraph near line 885), `CHANGELOG.md`

**Interfaces:**
- Produces: `FlushTiming{PhaseId phase; std::string_view phaseName; uint64_t nanoseconds; uint64_t startNanoseconds; uint64_t endNanoseconds;}`, fields in this order. `nanoseconds == endNanoseconds - startNanoseconds`. A render phase (no flush) records `startNanoseconds == endNanoseconds ==` the end of its last system, or the phase's start if none ran.

- [ ] **Step 1: Write the failing tests** in `timing.cpp` (through `add-test-case`):
  - `"a flush lies after its phase's systems and before the next phase"`: systems `before` (UpdateBefore), `update` (Update), timing on, `frame(0.0)` then `step()`. For each `FlushTiming` of a fixed-step phase: `flush.endNanoseconds >= flush.startNanoseconds`, `flush.nanoseconds == flush.endNanoseconds - flush.startNanoseconds`, `flush.startNanoseconds >= ` the `endNanoseconds` of every ran `SystemTiming` with the same `phase`; the UpdateBefore flush's `endNanoseconds <= ` the `startNanoseconds` of `update`.
  - `"a render phase records an empty flush at its end"`: a system in `Render`; its phase's `FlushTiming` has `startNanoseconds == endNanoseconds` and `>= ` the system's `endNanoseconds`.
- [ ] **Step 2: Run** `./spur test -R '^app\.timing$'`. Expected: FAIL to compile (`startNanoseconds` is not a member of `FlushTiming`).
- [ ] **Step 3: Implement.** Add the two fields; in `runSystems<true>` take `start`/`end` with `steady_clock::now()` around `flushPhase()` and store both through `detail::nanosecondsSince(timingOrigin_, …)`; in `runRenderPhase<true>` store `clockNanoseconds()` in both. Update the aggregate initializers in `rebuildTimingSlots` (`-Wextra` flags missing fields).
- [ ] **Step 4: Run** `./spur test -R '^app\.'`. Expected: PASS.
- [ ] **Step 5: Docs.** The `FlushTiming` sentence in `engine-and-systems.md`; `CHANGELOG.md` `## Unreleased` `### Added`: "`FlushTiming` records `startNanoseconds` and `endNanoseconds` on the timing clock."
- [ ] **Step 6: Commit** `feat(app): give each FlushTiming its start and end`.

---

### Task 2: `FrameRecord`, sequential mode

**Files:**
- Create: `engine/runtime/app/include/oly/app/frame_record.hpp`, `engine/runtime/app/src/frame_record.cpp`, `engine/runtime/app/tests/frame_record.cpp`
- Modify: `engine/runtime/app/include/oly/app/timing.hpp`, `engine.hpp`, `src/engine.cpp`, `engine/runtime/app/tests/CMakeLists.txt`, the app module's source list if it is explicit
- Docs: `docs/reference/cpp/engine-and-systems.md` (new section "The records of a frame" after `Engine::setTimingEnabled`), `docs/reference/glossary.md` (row "frame record"), `docs/explanation/architecture/app.md` line 70, `CHANGELOG.md`

**Interfaces:**
- Consumes: Task 1's `FlushTiming`.
- Produces (in `oly/app/timing.hpp`):

```cpp
struct StepTiming {
  uint64_t startNanoseconds;
  uint64_t endNanoseconds;
};
```

- Produces (in `oly/app/frame_record.hpp`, namespace `oly::app`):

```cpp
// One frame's timing records. The names in it stay valid until the next Engine::setTimingEnabled.
class FrameRecord {
 private:
  FrameTiming frame_{};
  uint32_t stepCount_ = 0;
  uint32_t maxSteps_ = 0;
  uint32_t stepSystemCount_ = 0;
  uint32_t stepFlushCount_ = 0;
  uint32_t threadCount_ = 0;
  std::vector<StepTiming> steps_;
  std::vector<SystemTiming> stepSystems_;
  std::vector<FlushTiming> stepFlushes_;
  std::vector<BlockTiming> stepBlocks_;
  std::vector<uint32_t> stepBlockCounts_;
  std::vector<SystemTiming> frameSystems_;
  std::vector<FlushTiming> frameFlushes_;

  friend class Engine;

 public:
  const FrameTiming& frame() const noexcept;
  std::span<const StepTiming> steps() const noexcept;
  std::span<const SystemTiming> stepSystems(uint32_t step) const;
  std::span<const BlockTiming> stepBlocks(uint32_t step, uint32_t slot) const;
  std::span<const FlushTiming> stepFlushes(uint32_t step) const;
  std::span<const SystemTiming> frameSystems() const noexcept;
  std::span<const FlushTiming> frameFlushes() const noexcept;
  uint32_t maxSteps() const noexcept;
  uint32_t stepSystemCount() const noexcept;
  uint32_t stepFlushCount() const noexcept;
};
```

  `slot` indexes `stepSystems(step)`. `stepSystems`, `stepBlocks` and `stepFlushes` take `step < steps().size()` and `slot < stepSystemCount()` (`OLY_ASSERT`, messages `"stepSystems: step %u of %u"` and alike). The step vectors are sized for `maxSteps_` steps; `steps()` returns the first `stepCount_`. Frame-phase systems have no blocks: extraction and render systems run without the pool (`engine.cpp`, `runSystem`).

- Produces (on `Engine`): `const FrameRecord& lastFrameRecord() const noexcept;` (the record of the last frame that returned with timing on; empty before it and while timing is off) and `bool pipelined() const noexcept;` (`config_.pipelined`). `frameTiming()` returns `lastFrameRecord().frame()`; the member `frameTiming_` goes away.

Engine state, private: `std::array<FrameRecord, 3> frameRecords_;` and three indices `finishedRecord_`, `writingRecord_`, `launchedRecord_` (Task 3 uses the third). Rules:
- `rebuildTimingSlots`, when registration is closed, sizes all three: `maxSteps_ = config_.maxStepsPerFrame`, `stepSystemCount_` = the slots of `fixedStepPhases_`, `stepFlushCount_ = fixedStepPhases_.size()`, `threadCount_ = pool_.threadCount()`, the frame vectors to the slots and phases of `extractionPhases_` then `framePhases_`. The names are filled once here, as the live slots are. `setTimingEnabled(false)` resets all three to empty `FrameRecord{}`.
- At the start of a timed frame (sequential), `writingRecord_` becomes an index other than `finishedRecord_` and `launchedRecord_`, and its `stepCount_` becomes 0.
- After each fixed step, timed, the thread that ran it appends the step to the record it writes: the step's bounds (`clockNanoseconds()` before and after `runFixedStep`), the contiguous fixed-step slice of `systemTimings_` (`firstTimingSlot_[fixedStepPhases_.front()]`, `stepSystemCount_` entries), the fixed-step slice of `flushTimings_`, and per slot the entries of `systemBlockTimings_[dispatch id]` (at most `threadCount_`: `mergeBusy` keeps one per thread; `OLY_ASSERT` it). Name it `recordStep(FrameRecord& record, uint64_t start, uint64_t end)`. Both step loops (`runSequentialFrame`, `runLaunchedSteps`) go through one helper that runs N steps and records them when timed.
- Where `frame()` stores `frameTiming_` today, it copies the extraction and frame slices into the writing record, stores `frame_`, and sets `finishedRecord_ = writingRecord_`.

- [ ] **Step 1: Write the failing tests** in the new suite `app.frame_record` (`oly_add_test(MODULE app NAME frame_record SOURCES frame_record.cpp ../../ecs/tests/support/alloc_counter.cpp SUPPORT engine/runtime/ecs/tests/support)`), fixture with `EngineConfig{.threadCount = threads}` and a doctest subcase per `threads ∈ {1, 4}`. Systems: `before` (UpdateBefore), `parallel` (Update, with a parallel query over enough entities to split into blocks, as `timing.cpp`'s block test builds), `extract` (Extract), `draw` (Render). Frames: `frame(0.0)`, then `frame(3.0 / 60)`.
  - `"a frame that runs three steps records three, in order"`: `steps().size() == 3`; `steps()[i].endNanoseconds <= steps()[i + 1].startNanoseconds`; for each step, `namesOf(stepSystems(step)) == {"before", "parallel"}`, all `ran`, each within the step's bounds; `frame().steps == 3`; `frame().stepsStartNanoseconds == steps()[0].startNanoseconds` within the step bounds (`<=`).
  - `"each step keeps the blocks of its own run"`: for each step, the sum of `stepBlocks(step, parallelSlot)[k].blocks == stepSystems(step)[parallelSlot].blocks > 0`; each block span lies inside the step's bounds; with 4 threads, at least one step has a block with `thread != 0`.
  - `"each step keeps its flushes, inside the step"`: `stepFlushes(step).size() == stepFlushCount()`; each flush starts at or after the ends of its phase's systems in that step and ends at or before the step's end.
  - `"the frame phases are recorded once"`: `namesOf(frameSystems())` contains `"extract"` and `"draw"`, both `ran`; `frameFlushes()` phase names are `Extract` then `Render`; they lie inside `[frame().extractStartNanoseconds, frame().renderEndNanoseconds]`.
  - `"a frame with no step records the frame phases only"`: after `frame(0.0)` alone, `steps().empty()`, `frameSystems()` not empty.
  - `"a hitch records maxStepsPerFrame steps"`: `frame(0.0)`, `frame(1.0)`; `steps().size() == 5`.
  - `"a finished frame stays readable during the next one"`: an extraction system reads `engine.lastFrameRecord()` through a frame resource holding `Engine*` (as `inspector_imgui`'s `FrontendHandle` does) and copies `steps().size()` and `steps()[0].startNanoseconds` out; after frame k+1 (which also runs steps), the copied values equal the ones read from `lastFrameRecord()` right after frame k returned.
  - `"timing off records nothing"`: no `setTimingEnabled`; `lastFrameRecord().steps().empty()`, `frameSystems().empty()`, `frameTiming().steps == 0`. Then on, three frames, off: the same checks hold.
  - `"a warm timed frame allocates no more than an untimed one"`: two engines on equal worlds, one timed; 5 warm-up frames of 2 steps each; the `allocationCount()` delta over 20 more frames of the timed engine equals the untimed one's.
- [ ] **Step 2: Run** `./spur test -R '^app\.frame_record$'`. Expected: FAIL to compile (`frame_record.hpp` missing).
- [ ] **Step 3: Implement** `FrameRecord` and the engine rules above.
- [ ] **Step 4: Run** `./spur test -R '^app\.'` and `./spur tsan-test`. Expected: PASS; the existing `timing` and `pipeline` cases unchanged.
- [ ] **Step 5: Docs.** "The records of a frame" in `engine-and-systems.md`: `lastFrameRecord`, what a step record holds, the validity (until the next frame returns, names until the next `setTimingEnabled`), `pipelined()`. Glossary row: "frame record: the timing records of every fixed step and frame phase of one frame | `Engine::lastFrameRecord`; `FrameRecord`, `StepTiming`". `CHANGELOG.md` `### Added`.
- [ ] **Step 6: Commit** `feat(app): keep the timing records of every fixed step of a frame`.

---

### Task 3: `FrameRecord`, pipelined mode

**Files:**
- Modify: `engine/runtime/app/src/engine.cpp`
- Test: `engine/runtime/app/tests/pipeline.cpp` (native only, as today)
- Docs: the section of Task 2 gains the pipelined sentence

**Interfaces:**
- Consumes: Task 2's records and indices.
- Produces: in pipelined mode, `lastFrameRecord()` after frame k+1 holds the steps frame k launched (the ones frame k+1 joined), plus frame k+1's own extraction and render.

Rotation, the part the tests do not determine:
- `runLaunchedSteps` appends each step to `frameRecords_[launchedRecord_]` on the simulation thread.
- In `runPipelinedFrame`, after the join and before the launch: `writingRecord_ = launchedRecord_` (it holds the joined steps), then `launchedRecord_` becomes the index that is neither `writingRecord_` nor `finishedRecord_`, with `stepCount_ = 0`.
- `finishedRecord_ = writingRecord_` at frame end, as in Task 2. Three records make this work without copying: the finished one is read during the whole next frame while the simulation thread fills another.

- [ ] **Step 1: Write the failing tests** in `pipeline.cpp`, subcases for `threadCount ∈ {1, 4}`, `pipelined = true`:
  - `"a pipelined frame records the steps it joined"`: `frame(0.0)`, `frame(3.0 / 60)` (launches 3), `frame(3.0 / 60)` (joins them, launches none); `lastFrameRecord().steps().size() == 3` and `frame().steps == 3`; every `stepSystems` entry `ran` with `thread` 0 or a pool thread.
  - `"no step is recorded twice or lost"`: 30 frames at irregular times; the sum of `lastFrameRecord().steps().size()` read after each frame equals the engine's step counter (`engine.steps()` or the accessor the fixture already uses) after a final `waitForSimulation` and one more frame.
  - `"the steps run beside the previous frame's render"`: a render system that sleeps 20 ms and a step system that sleeps 1 ms; after the frame that joins the steps, `lastFrameRecord().steps()[0].startNanoseconds <` the `renderEndNanoseconds` of the record read after the previous frame.
- [ ] **Step 2: Run** `./spur test -R '^app\.pipeline$'`. Expected: FAIL (steps empty in pipelined mode).
- [ ] **Step 3: Implement** the rotation.
- [ ] **Step 4: Run** `./spur test -R '^app\.'` and `./spur tsan-test`. Expected: PASS, no TSan report.
- [ ] **Step 5: Commit** `feat(app): record the steps of a pipelined frame`.

---

### Task 4: the `profiler` plugin: start, copy, ring, freeze

**Files:**
- Create: `plugins/profiler/native/CMakeLists.txt`, `include/oly/profiler/plugin.hpp`, `src/plugin.cpp`, `tests/CMakeLists.txt`, `tests/recorder.cpp`
- Modify: `plugins/CMakeLists.txt` (add `add_subdirectory(profiler/native)` with the unguarded plugins), `engine/runtime/app/tests/contract_death.cpp` or the plugin's own death mechanism (follow `add-test-case`)
- Docs: `docs/reference/plugins/profiler.md` (new, the shape of `inspector.md`), `docs/reference/plugins/README.md` row (`PLUGINS profiler`, `native`, `web`), `docs/README.md` row, `CHANGELOG.md`

**Interfaces:**
- Consumes: `Engine::lastFrameRecord()`, `Engine::pipelined()`, `Engine::threadCount()`, `Engine::timingEnabled()`, `FrameRecord` accessors.
- Produces (namespace `oly::profiler`):

```cpp
// The extraction phase, before app::Extract, where the profiler copies the frame that finished.
struct Record {};

struct Options {
  uint32_t frames = 600;
};

enum class IntervalKind : uint8_t { Frame,
                                    Step,
                                    Extract,
                                    Render,
                                    System,
                                    Blocks,
                                    Flush };

inline constexpr uint32_t FramesLane = 0;
inline constexpr uint32_t FrameThreadLane = 1;
inline constexpr uint32_t SimulationLane = 2;
inline constexpr uint32_t FirstWorkerLane = 3;

struct Interval {
  uint64_t startNanoseconds;
  uint64_t endNanoseconds;
  std::string_view name;
  std::string_view phaseName;
  uint32_t lane;
  uint32_t blocks;
  IntervalKind kind;
};

struct FrameSample {
  uint64_t number;
  app::FrameTiming timing;
  std::span<const Interval> intervals;
};

class Plugin final : public app::Plugin {
 public:
  void install(app::Engine& engine) override;

  // Turns timing on and registers the copy system: before the first frame (OLY_ASSERT). Nothing else may turn timing
  // off or on again while it records.
  void start(const Options& options = {});
  bool started() const noexcept;
  void setFrozen(bool frozen) noexcept;
  bool frozen() const noexcept;

  uint32_t frameCount() const noexcept;
  FrameSample frame(uint32_t index) const;
  uint32_t laneCount() const noexcept;
  std::string laneName(uint32_t lane) const;
};
```

- `frame(0)` is the oldest kept frame. `number` counts the frames the copy system saw, frozen ones included.
- Lanes: frame and step bounds, `Extract` and `Render` bounds on `FramesLane`; a `SystemTiming` or `BlockTiming` with `thread >= 1` on `FirstWorkerLane + thread - 1`; with `thread == 0`, a step record goes to `SimulationLane` when `pipelined()` and to `FrameThreadLane` otherwise, a frame-phase record always to `FrameThreadLane`. Names: `"frames"`, `"frame"`, `"simulation"`, `"worker 1"`… `laneCount() == FirstWorkerLane + threadCount - 1`.
- Intervals per frame: one `Frame` (`frame()` bounds: earliest to latest of its fields that are set), one `Step` per step, one `Extract`, one `Render`, one `System` per `SystemTiming` that `ran`, one `Blocks` per `BlockTiming` (name = its system's name, `blocks` = its count), one `Flush` per `FlushTiming` (name = phase name).
- `install` stores the engine and registers nothing. `start` asserts `options.frames >= 1`, calls `setTimingEnabled(true)`, adds the phase `Record` (`app::Extraction{}`, `.before<app::Extract>()`) and the system `"profiler.record"`, reached through a frame resource `detail::RecorderHandle{Plugin*}` (the `inspector_imgui` pattern).
- The copy system: on its first run it skips (no frame finished yet) and sizes the ring: interval capacity = `frames × (one-step frame at its largest) + (maxSteps − 1) × (one step at its largest)`, where a step at its largest is `1 + S + S × T + F` (`S = stepSystemCount()`, `F = stepFlushCount()`, `T = threadCount`) and the outside of the steps is `3 + frameSystems().size() + frameFlushes().size()` (`Frame`, `Extract`, `Render`). Later runs: when `frozen()`, only count the frame; else `OLY_ASSERT(engine.timingEnabled(), "profiler: timing turned off while the profiler records")`, count the frame's intervals, and write them contiguously after the newest frame, from index 0 when they do not fit before the end, evicting the oldest frames whose intervals they overlap and the oldest when `frames` are kept. No allocation after the first run.

- [ ] **Step 1: Write the failing tests** (`oly_add_test(MODULE profiler NAME recorder SOURCES recorder.cpp …alloc_counter.cpp SUPPORT engine/runtime/ecs/tests/support)`):
  - `"installed and not started, the profiler changes nothing"`: `started() == false`, `timingEnabled() == false`, no system named `"profiler.record"` after enabling timing by hand for the check.
  - `"started, it keeps one sample per finished frame"`: `start({.frames = 4})`, 3 frames: `frameCount() == 2` (the first run skips); `frame(1).number == frame(0).number + 1`; `frame(1).timing` equals the `lastFrameRecord().frame()` read after the second frame.
  - `"each system run, block span and flush is one interval, on its lane"`: threads 4, a parallel system; every `ran` `SystemTiming` of the copied frame appears once as a `System` interval with the same start and end; every `BlockTiming` appears once as `Blocks` on `FirstWorkerLane + thread - 1` or `FrameThreadLane`; flush count equals the record's.
  - `"a pipelined step runs on the simulation lane"` (native only): `pipelined = true`; step `System` intervals with thread 0 have `lane == SimulationLane`; frame-phase ones `FrameThreadLane`.
  - `"the steps beside frame k's render are in frame k + 1 and fall inside frame k's window"` (native only): as Task 3's overlap test; some `Step` interval of `frame(k + 1)` starts before `frame(k).timing.renderEndNanoseconds`.
  - `"the ring keeps the last N frames"`: `frames = 3`, 10 frames: `frameCount() == 3`, numbers consecutive and the newest equals the frames seen minus the skipped first.
  - `"a hitch evicts the oldest frames instead of overflowing"`: `frames = 2`, then one frame of `maxStepsPerFrame` steps: every kept sample's intervals are intact (their `Frame` interval first, starts inside the frame bounds) and `frameCount() >= 1`.
  - `"frozen, it keeps its frames"`: `setFrozen(true)`, 5 frames: the samples are unchanged; `setFrozen(false)`, 1 frame: the newest number jumped by 6.
  - `"a warm copy allocates nothing"`: after `frames` + 2 frames, the `allocationCount()` delta over 20 frames equals the same engine's delta with timing on and no profiler (as in Task 2).
  - Death case `"profiler_timing_off"`: started, one frame, `setTimingEnabled(false)`, one frame → `OLY_ASSERT` with `"profiler"`, `"timing turned off"`.
  - Death case `"profiler_start_after_first_frame"`: `frame(0.0)` then `start()` → assert `"start"`, `"first frame"`.
- [ ] **Step 2: Run** `./spur test -R '^profiler\.'`. Expected: FAIL (target missing).
- [ ] **Step 3: Implement** the plugin.
- [ ] **Step 4: Run** `./spur test -R '^(app|profiler)\.'`, `./spur tsan-test -R '^profiler\.'`, and `PRESET=wasm-debug ./spur test -R '^profiler\.'`. Expected: PASS (the pipelined cases skipped on WASM by the same `if(NOT EMSCRIPTEN)` rule `app.pipeline` uses).
- [ ] **Step 5: Docs.** `profiler.md`: turn it on (`start` from a game or a tool; what `inspector_imgui` does), phase `Record`, system `profiler.record`, lanes, the ring and its eviction, freeze, the cost (filled in Task 8). README rows; `CHANGELOG.md` `### Added`.
- [ ] **Step 6: Commit** `feat(profiler): keep the last frames of the engine's timing records`.

---

### Task 5: the trace export

**Files:**
- Create: `plugins/profiler/native/src/trace.cpp`, `plugins/profiler/native/tests/trace.cpp`, `plugins/profiler/native/tests/trace_reader.hpp` (test-only reader of the subset the writer emits)
- Modify: `include/oly/profiler/plugin.hpp`
- Docs: `profiler.md` gains "The trace file"; `docs/explanation/architecture/jobs.md` line 49 ends with a pointer to the profiler; `CHANGELOG.md`

**Interfaces:**
- Produces on `profiler::Plugin`:

```cpp
void writeTrace(std::ostream& out) const;
// False when the file cannot be opened or written; a failed write may leave a partial file.
bool writeTrace(const std::filesystem::path& path) const;
```

Format (the Chrome trace event JSON that ui.perfetto.dev and `chrome://tracing` open):
- `{"traceEvents":[ … ]}`, one process `"pid":1`, `"tid"` = lane.
- First, per lane, `{"name":"thread_name","ph":"M","pid":1,"tid":<lane>,"args":{"name":"<laneName>"}}` and `{"name":"thread_sort_index","ph":"M","pid":1,"tid":<lane>,"args":{"sort_index":<lane>}}`.
- Then, frames oldest first, each interval as `{"name":…,"cat":…,"ph":"X","ts":…,"dur":…,"pid":1,"tid":<lane>,"args":{…}}`. `cat`: `"frame"` for `Frame`, `Step`, `Extract`, `Render` (names `"frame <number>"`, `"step <i>"`, `"extract"`, `"render"`); `"system"` with args `{"phase":…,"blocks":…}`; `"blocks"` with args `{"blocks":…}`; `"flush"` with name = phase name.
- `ts` and `dur` in microseconds, printed exactly from nanoseconds as `<ns / 1000>.<ns % 1000, 3 digits>`; no floating point.
- Strings escaped: `"` → `\"`, `\` → `\\`, control characters → `\u00XX`.

- [ ] **Step 1: Write the failing tests** (`profiler.trace`):
  - `"the trace holds every interval once, on its lane"`: threads 4, a parallel system, 3 frames; parse `writeTrace(stream)` with `trace_reader.hpp`; the count of `"ph":"X"` events equals the sum of `frame(i).intervals.size()`; each `System` interval matches one event by `name`, `tid`, `ts`, `dur`.
  - `"a block span nests inside its system on the system's thread"`: for each `"blocks"` event whose `tid` equals its system's event `tid`, `ts >= system.ts` and `ts + dur <= system.ts + system.dur` (compared as integer nanoseconds parsed back).
  - `"every lane is named"`: one `thread_name` per lane, names `"frames"`, `"frame"`, `"simulation"`, `"worker 1"`… `"worker 3"`.
  - `"a name with a quote or a backslash stays valid JSON"`: a system named `a"b\c`; the reader parses the trace and returns that name back.
  - `"times are exact microseconds"`: an interval of 1 234 567 ns from origin prints `"ts":1234.567`.
  - `"an unwritable path returns false"`: `writeTrace("missing/folder/trace.json") == false`.
- [ ] **Step 2: Run** `./spur test -R '^profiler\.trace$'`. Expected: FAIL to compile (`writeTrace` missing).
- [ ] **Step 3: Implement** `trace.cpp`.
- [ ] **Step 4: Run** `./spur test -R '^profiler\.'`. Expected: PASS.
- [ ] **Step 5: Docs and commit** `feat(profiler): write the kept frames as a Perfetto trace`.

---

### Task 6: the Profiler window in `inspector_imgui`

**Files:**
- Create: `plugins/inspector_imgui/native/src/profiler_panel.hpp`, `src/profiler_panel.cpp`
- Modify: `plugins/inspector_imgui/native/CMakeLists.txt` (`PLUGINS inspector render2d profiler`), `src/plugin.cpp`, `src/frontend.hpp`, `src/frontend.cpp`, `tests/overlay.cpp`
- Docs: `docs/reference/plugins/inspector-imgui.md` ("The panel" gains "The Profiler window"; "Turn it on" says it starts the profiler with a Window), `docs/reference/plugins/README.md` (`brings inspector and profiler`), `CHANGELOG.md` (`### Breaking`: a game with `inspector_imgui` runs with timing on when it has a window)

**Interfaces:**
- Consumes: Task 4's `Plugin` (`frameCount`, `frame`, `laneCount`, `laneName`, `setFrozen`, `frozen`, `pipelined` lanes), Task 5's `writeTrace(path)`.
- Produces: `inspector_imgui::detail::ProfilerPanel` with `explicit ProfilerPanel(profiler::Plugin& profiler)`, `void draw()` (inside the ImGui frame `Frontend::build` runs), `bool contains(float x, float y) const` (the window's last rectangle). `FrontendHandle` gains `profiler::Plugin* profiler`. `Plugin::install`, when a Window exists, calls `engine.plugin<profiler::Plugin>().start()` before inserting the handle.

The window (spec §5.3):
- a strip of `frameCount()` bars, height ∝ frame duration, a line at 16.6 ms; a click selects a frame (default: the newest; while not frozen, the selection follows the newest);
- the timeline of the selected frame over the time window `[frame start, frame end + 10 %]`, drawing every interval of the selected frame and of its two neighbours on each side that intersects the window (pipelined steps sit in frame k + 1); one row per lane, the simulation row only when the profiler is pipelined; `Frame`, `Step`, `Extract`, `Render` as marks on the "frames" row; mouse wheel zooms around the cursor, drag pans;
- a tooltip on hover: name, phase, duration in ms, blocks;
- buttons "Freeze"/"Resume" (`setFrozen`) and "Write trace", which writes `trace-<newest number>.json` in `SDL_GetBasePath()` and shows the path, or `"cannot write <path>"`.

- [ ] **Step 1: Write the failing tests** in `overlay.cpp`, using the existing `Session`, `click` and id helpers:
  - update `"without a Window the plugin registers nothing"`: install `profiler::Plugin` before `inspector_imgui::Plugin`; add `CHECK_FALSE(engine.plugin<oly::profiler::Plugin>().started())`.
  - `"with a Window the profiler records and the Profiler window is drawn"`: `session.frames(5)`; `profiler.started()`, `frameCount() > 0`, `ImGui::FindWindowByName("Profiler") != nullptr`.
  - `"the Freeze button freezes the profiler"`: click the button's rectangle; `profiler.frozen()`; one more click resumes.
  - `"a click on the Profiler window does not reach the action map"`: as the existing case for the Inspector panel, inside the Profiler window's rectangle.
  - `"Write trace writes a file next to the executable"`: click; the file `SDL_GetBasePath()/trace-<n>.json` exists; remove it after.
- [ ] **Step 2: Run** `./spur native-games-test -R '^inspector_imgui\.'`. Expected: FAIL.
- [ ] **Step 3: Implement** the panel; `Frontend::consume` treats a press or motion inside `profilerPanel_.contains` as it treats the Inspector panel.
- [ ] **Step 4: Run** `./spur native-games-test -R '^inspector_imgui\.'` and `./spur test`. Expected: PASS.
- [ ] **Step 5: Docs and commit** `feat(inspector_imgui): draw the profiler's frames as a timeline`.

---

### Task 7: the Enxame writes a trace

**Files:**
- Modify: `games/enxame/native/command_line.hpp`, `command_line.cpp`, `games/enxame/native/headless.cpp`, `games/enxame/cmake/game.cmake`
- Create: `games/enxame/tests/check_trace.cmake`
- Docs: the Enxame's options page (where `--hash-trace` is documented; find it with `grep -rn "hash-trace" docs games/enxame`), `CHANGELOG.md` only if that page is public API (it is not: the Enxame is the validation game)

**Interfaces:**
- Consumes: `profiler::Plugin::start`, `writeTrace(path)`.
- Produces: `LaunchOptions::trace` (`std::optional<std::string>`), option `--trace <file>`.

Rules:
- `profiler` goes on both `PLUGINS` lists of `game.cmake` (web `enxame_s5` and native `enxame`) explicitly; installed, it does nothing until started (D1).
- Usage errors, exit 64: `"--trace needs a file"`; `"--trace needs timing on"` with `--timing off`; `"--trace is for --headless"` without `--headless`.
- In the headless `Instance`, after `setUpGame` and before the first frame: `engine.plugin<oly::profiler::Plugin>().start()` when `options.trace`. After the run: `writeTrace(*options.trace)`; on false, `"enxame: cannot write <file>"` on stderr and exit 1. The run's JSON is written as before.

- [ ] **Step 1: Write the failing tests** in `game.cmake`:
  - `enxame_expect_exit(trace_needs_a_file 64 "--trace needs a file" --headless --scenario S1 --size 1000 --commit test --out @OUT@ --trace)`
  - `enxame_expect_exit(trace_needs_timing 64 "--trace needs timing on" --headless --scenario S1 --size 1000 --timing off --commit test --out @OUT@ --trace t.json)`
  - `enxame_expect_exit(trace_needs_headless 64 "--trace is for --headless" --scenario S1 --size 1000 --trace t.json)`
  - `enxame_expect_exit(unwritable_profile_trace 1 "cannot write missing/folder/trace.json" --headless --scenario S1 --size 1000 --steps 3 --commit test --out @OUT@ --trace missing/folder/trace.json)`
  - `enxame_check_hash(S1_traced S1 0xa32813f53bc7a507 --headless --scenario S1 --size 1000 --steps 120 --threads 8 --pipelined --trace ${CMAKE_CURRENT_BINARY_DIR}/hash_S1_traced.trace.json --commit test)`
  - `enxame.trace.S1`: runs `--headless --scenario S1 --size 1000 --steps 5 --threads 8 --pipelined --commit test --out <json> --trace <trace>`; `check_trace.cmake` parses the trace with `string(JSON)`: `traceEvents` is an array; a `thread_name` event names `"simulation"` and at least one `"worker <k>"`; every `"ph":"X"` event has numeric `ts` and `dur`; every system name in the run JSON's `systems` appears as a `"cat":"system"` event.
- [ ] **Step 2: Run** `./spur native-games-test -R '^enxame\.(usage|trace|hash)\.'`. Expected: the new tests FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `./spur native-games-test -R '^enxame\.'` and `./spur games-test`. Expected: PASS; every `enxame.hash.*`, `enxame.save.*`, `enxame.streaming.*`, `enxame.waves.*` and `enxame.web.hash.S5` unchanged.
- [ ] **Step 5: Commit** `feat(enxame): write a profiler trace from a headless scenario`.

---

### Task 8: the gate

**Files:**
- Modify: `games/enxame/compare/compare.sh` and `inside.sh` only if compare mode cannot pass run options (below), `docs/reference/benchmarks/enxame/README.md` (new section "Phase 7a"), `docs/reference/plugins/profiler.md` (measured cost), `docs/reference/limits.md`, `CHANGELOG.md`

- [ ] **Step 1: Gate 1 and 5, full suites.** `./spur test`, `./spur tsan-test`, `./spur native-games-test`, `./spur windows-test`, `./spur games-test`, `PRESET=wasm-debug ./spur test`, `./spur format-check`. Expected: all PASS; `essentials3d` green.
- [ ] **Step 2: Gate 2, timing off against `f255441`.** On the host: `ENXAME_RUN_ARGUMENTS="--timing off" sh games/enxame/compare/compare.sh f255441 HEAD`. If compare mode ignores `ENXAME_RUN_ARGUMENTS` (its header says it is for `--single`), first make `inside.sh` pass it to both sides of a compare, document it in the header, and commit that alone. Then run the benchmarks of `engine/testing/bench` at both commits the way their README says. Expected: every p50 ratio inside the A/A noise table of `docs/reference/benchmarks/enxame/README.md`. Record the table in the "Phase 7a" section.
- [ ] **Step 3: Gate 4, cost of the recorder.** `ENXAME_RUN_ARGUMENTS="--threads 8 --pipelined --trace /tmp/s1.trace.json" sh games/enxame/compare/compare.sh --single HEAD S1` at size 100 000, against the same without `--trace`. Record the ratio of step p50 (hypothesis: under 2 %), the ring's interval capacity and bytes (`capacity × sizeof(Interval)`), in the "Phase 7a" section and in `profiler.md`. A ratio over 2 % is recorded as measured, not hidden; tell the user.
- [ ] **Step 4: Gate 3 and 4 by hand.** Open the S1 trace at ui.perfetto.dev: one lane per thread, each system and block span visible, steps on the simulation lane overlapping the render of the frame before. Ask the user to run the window build on Windows: panel shown, a frame frozen, the trace written. Record both in the "Phase 7a" section.
- [ ] **Step 5: Docs.** `limits.md`: the row "MSVC and macOS | 7" becomes "MSVC | 7c"; macOS moves to *Not planned* with "no Apple SDK in the Docker toolchain". `CHANGELOG.md` complete for the phase.
- [ ] **Step 6: Commit** `docs(benchmarks): record the gate of phase 7a`.
