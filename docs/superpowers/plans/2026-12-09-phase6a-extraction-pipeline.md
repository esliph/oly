# Phase 6a — extraction and the simulation/render pipeline Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Render systems read a snapshot that `Extract` systems fill at a short synchronization point, so that with
`EngineConfig::pipelined` the fixed steps of frame k+1 run on a simulation thread while the frame thread runs the render
phases of frame k, with the same replay hash as the sequential mode.

**Architecture:** `app` gains a new schedule kind (`Extraction`, built-in phase `Extract`), double-buffered snapshots
owned by the `Engine`, a second resource store (*frame resources*) outside the `World`, and three parameters
(`ExtractInto<T>`, `Extracted<T>`, `FrameRes<T>`) plus `LateActions`. Registration refuses a `World` parameter in a render
phase and a frame-side parameter in a fixed-step or rebuild phase. With the pipeline on, `frame` joins the running steps,
applies the queued host input, extracts, swaps, launches the next steps on one engine-owned `std::thread` and runs the
render phases. `camera2d` publishes a late camera. The Enxame draws from a game snapshot and its harness gets a CPU
render workload to measure the overlap.

**Tech Stack:** C++20, doctest, CMake, Docker through `./spur`; SDL3 (`SDL_Renderer`), Dear ImGui; TypeScript.

**Spec:** `docs/superpowers/specs/2026-12-09-phase6a-extraction-pipeline-design.md` (called *the design*). Read it before
any task. Background: the roadmap `docs/superpowers/specs/2026-11-24-aaa-roadmap-design.md` (row 15, rules 1, 4, 7).

## Decisions this plan adds to the design

**[author decision]** unless marked otherwise. They fill design §10; every task uses these names.

- **Names.** Schedule tag `app::Extraction`, `ScheduleKind::Extraction`, built-in phase `app::Extract`. Registration
  `Engine::addSnapshot<T>()`. Parameters `ExtractInto<T>` (the back instance, mutable) and `Extracted<T>` (the front
  instance, `const`). Frame resources: `Engine::insertFrameResource<T>(T)`, `frameResource<T>()`,
  `tryFrameResource<T>()`, parameter `FrameRes<T>` (`T` or `const T`). Late input: parameter `LateActions`. Option
  `EngineConfig::pipelined`. Wait call `Engine::waitForSimulation()`. Host input queue `input::InputQueue`, reached through
  `Engine::hostInput()`.
- **Render phases** are the phases of `ScheduleKind::Frame` (the built-in `Render` and any a plugin adds). Phase order of a
  frame: the extraction phases, a swap, the render phases. A constraint between an extraction phase and a render phase is
  the existing "different schedules" error (`schedule_graph.cpp`); none is needed, extraction always runs first.
- **Every non-hidden frame extracts and renders, in both modes, including the frame that only records the time** (it
  launches 0 steps). The design asks it for the pipelined first frame; doing it in both modes keeps one frame contract.
  This changes today's "the first frame does not run `Render`": tests that count render calls are updated in Task 3.
- **Where the refusal lives.** `Access` gains three fields that each parameter's `declare` fills with its own type name
  (`core::typeName`), first one wins: `worldParameter` (`Query`, `Lookup`, `Res`, `Commands`, `Events`, `Tasks`,
  `StateRequest`, `ecs::World&`), `frameParameter` (`FrameRes`, `Extracted`, `ExtractInto`, `LateActions`) and
  `backSnapshotParameter` (`ExtractInto`). `closeRegistration` checks them against the phase's kind, because a phase a
  plugin declares later is known only there, and adds an error to the existing list (one `OLY_ASSERT` at the first frame).
  Fixed step and rebuild refuse `frameParameter`; a render phase refuses `worldParameter` and `backSnapshotParameter`; an
  extraction phase takes anything. `Res` refuses in a render phase even for an engine control (`ActionMap`,
  `PauseRequest`, `Scheduler`, `AssetServer`): the simulation owns them. A C API script system (`ecs::World&`) is
  therefore refused in `Render`: the TypeScript template draws in `Extract`.
- **Conflict ids** reuse `ecs::resourceId` of a wrapper type, as `StateRequest` already does: `detail::SnapshotFront<T>`,
  `detail::SnapshotBack<T>`, `detail::FrameResourceKey<T>`. Two `Extract` systems that write one snapshot must be ordered;
  a front read and a back write never conflict.
- **Per-buffer tick.** `SystemEntry` gains `std::array<ecs::Tick, 2> lastRunTickByBuffer{0, 0}`. For an extraction system
  `runSystem` passes `lastRunTickByBuffer[back]` as `ChangeTicks::lastRun` and stores the tick there. One front index for
  every snapshot; `back = 1 - front`. Nothing in `table`, `archetype`, `query*`, `command_buffer` or `world` changes; if a
  task finds it must, it runs `spec-conformance-reviewer` and `perf-reviewer` (`CLAUDE.md`).
- **A render phase touches nothing of the simulation.** It reserves no change tick, appends no output and does not flush
  (its `FlushTiming` stays at 0 ns). Its `StepInfo` and its state conditions read copies taken at the synchronization
  point: `renderStep_` (time, `fixedDeltaTime`, interpolation, `paused`, `launchedSteps`) and `renderMachineStates_`.
- **`StepInfo::launchedSteps`** (`uint32_t`, default 0): the fixed steps this frame launched, in a render phase with the
  pipeline on; 0 everywhere else. Its `interpolation` is the one computed when the extracted steps were launched.
- **Host input.** `input::InputQueue` records `buttonDown`, `buttonUp` and `pointerMove` in arrival order; `applyTo(ActionMap&)`
  replays and empties it. The `Engine` applies it at the start of `frame` (pipeline off) or after the join (on). Then it
  copies the map into `lateActions_` and calls `capture()` on the copy, so `LateActions` holds exactly what the next
  launched steps read. `Engine::actions()` stays and waits for the simulation: bindings and tests keep working; a host
  that wants the overlap uses `hostInput()`.
- **What waits.** `waitForSimulation()` returns at once on the simulation thread and when nothing runs. It never throws:
  an exception the steps threw stays for the next `frame`. These calls wait first: `world()`, `assets()`, `service()`,
  `save()`, `setHidden()`, `actions()`, `schedule()`, `pause()`, `resume()`, `paused()`, `time()`, `requestState()`,
  `state()`, `emit()`/`emitById()`, `setTimingEnabled()`. No debug check of a direct `World` access without the wait
  (design §9): it needs a `World` hook, an anti-goal.
- **Timings stay readable between frames.** The simulation writes its own working timing slots. `systemTimings()`,
  `flushTimings()` and `blockTimings()` return a published copy: the fixed-step and rebuild slots are copied at the join,
  the frame slots after the render phases. With the pipeline on, after frame k+1 returns, the fixed-step entries hold the
  last step launched by frame k. New `Engine::frameTiming()` returns a `FrameTiming` (below). `SystemTiming::thread` 0 is
  "the thread that called into the pool": the simulation thread with the pipeline on.
- **`EngineConfig::pipelined` on a build without threads** (`OLY_HAS_THREADS == 0`, the web) is an `OLY_ASSERT` in the
  `Engine` constructor. `app` gets the same `OLY_HAS_THREADS` definition `assets` has (`engine/runtime/assets/CMakeLists.txt`).
- **Native host.** `runGame` constructs the `Engine`, inserts `Surface` as a frame resource, then calls `setUpGame`.
  `run.cpp` reads it with `tryFrameResource<Surface>()`. `InputTranslation` writes `engine.hostInput()`.
- **Inspector.** `inspector_imgui` keeps `detail::FrontendHandle` as a frame resource. `Frontend::draw` splits into
  `build(const StepInfo&)` (`NewFrame`, widgets, edits, `ImGui::Render`) run by `inspector_imgui.buildPanel` in
  `app::Extract`, and `submit()` (the draw data) run by `inspector_imgui.drawOverlay` in `Overlay`.
- **Late camera.** `camera2d` exposes `Camera advanceCamera(Camera camera, CameraInput input, float deltaTime)` with
  `struct CameraInput { input::Vector2 pan; bool zoomIn; bool zoomOut; }`, called by `moveCamera` and by the late camera.
  Snapshot `camera2d::ExtractedCamera { Camera camera; }`, frame resource `camera2d::LateCamera { Camera camera; }`, a new
  render phase `camera2d::LateView` before `app::Render`. In a paused render frame the late camera does not move: a pause
  a system requests inside the launched steps shows one frame late (accepted, documented).
- **Enxame snapshot.** `games/enxame/native/draw_snapshot.{hpp,cpp}`, shared by the window build and the harness:
  `struct Sprite { float x; float y; float size; Color color; }`, `struct DrawSnapshot { std::vector<Sprite> sprites;
  std::vector<TilePosition> blockedTiles; TilePosition base; float tileSize; bool mapFilled; }`. Sprites are cleared and
  refilled each extraction (capacity kept, no allocation after warmup). The tile map does not change during a run, so the
  blocked tiles are extracted once per buffer (`mapFilled`) and culled by the late camera at draw time.
- **CPU render workload.** `games/enxame/native/render_workload.{hpp,cpp}`: frame resource `VertexBuffer {
  std::vector<Vertex> vertices; }`, `struct Vertex { float x; float y; uint8_t red, green, blue, alpha; }`, render
  system `writeVertices` writes 4 per sprite (center ± half size). Harness options `--pipelined` and
  `--render-workload`; gate 2 runs without either, so phase 0's comparison is unchanged.

## Global Constraints

- Roadmap rule 1: no 2D type or rule in `core`, `ecs`, `app`, `input` or `capi`. The snapshot mechanism knows a type and
  two buffers, never positions, sprites or cameras.
- No change in `table`, `archetype`, `query*`, `command_buffer` or `world` (design approach B rejected).
- The pipeline never changes a replay: S5's `World` hash `0x21c16d888746fd84` with the pipeline on and off, on 1 and 8
  threads, and on `web`. `enxame.hash.*` keep their values.
- No render system reads or writes the `World` while the simulation thread runs; registration enforces it.
- `Extract` and render phases run on the frame thread only (`RunContext::pool` null). Only the simulation thread (or the
  frame thread with the pipeline off) calls into the `JobPool`.
- `EngineConfig::pipelined` is off by default **[user decision]**. `web` and the TypeScript client stay sequential.
- `OLY_ASSERT` messages name the operation, the system and the parameter or type.
- Public API changes update `docs/` and `CHANGELOG.md` `## Unreleased` in the same commit
  (`docs/reference/contributor/docs-style.md`); new terms go in `docs/reference/glossary.md` (snapshot, extraction,
  extraction phase, render phase, frame resource, pipeline, synchronization point, late camera).
- New tests go through the `add-test-case` skill. S1–S8 workloads stay frozen (rule 7); the CPU render workload is frozen
  at Task 11 and its baseline is the pipeline-off run of the same commit.
- Code style: `docs/reference/contributor/code-style.md`, `./spur format <files>`. Blank lines separate steps; tests are
  Arrange, Act, Assert; comments only for a reason or a non-local contract.

## Review Focus

1. **An exception on the simulation thread, then `frame` again, or the `Engine` destroyed.** The next `frame` rethrows it
   once; the one after recovers like `recoverFromInterruptedFrame`; the destructor joins and never throws. Test in Task 8.
2. **Engine calls from inside a step.** A system, handler, task or state hook on the simulation thread that calls
   `engine.world()`, `emit`, `requestState` or `pause` must not wait for itself. Test in Task 8.
3. **The host reads its `World` after `waitForSimulation()`.** It sees the same state as the sequential mode after the
   same frame: the per-frame hash trace is equal. Test in Task 8 (toy world) and Task 11 (`--hash-trace`).
4. **Frames that launch 0 steps, and hiding mid-run.** Extraction still runs; an `Extract` system with `Changed<T>` sees
   the changes since the last fill of the same buffer; `setHidden(true)` while steps run waits, then releases the buttons.
   Tests in Task 3 and Task 8.
5. **A frame-side parameter in a fixed-step phase a plugin declares after the system is added.** Refused at the first
   frame, the message names the system and the parameter. Test in Task 6.

---

### Task 1: The simulation thread

**Files:**
- Create: `engine/runtime/app/src/simulation_thread.hpp`, `engine/runtime/app/src/simulation_thread.cpp`
- Modify: `engine/runtime/app/CMakeLists.txt` (source; `OLY_HAS_THREADS` as in `engine/runtime/assets/CMakeLists.txt`)
- Test: `engine/runtime/app/tests/simulation_thread.cpp`, registered in `engine/runtime/app/tests/CMakeLists.txt`

**Interfaces:**
- Produces:

```cpp
namespace oly::app::detail {
  class SimulationThread {
   public:
    SimulationThread() = default;
    SimulationThread(const SimulationThread&) = delete;
    SimulationThread& operator=(const SimulationThread&) = delete;
    // Waits for the launched work, then stops and joins; a pending exception is dropped.
    ~SimulationThread();

    // Starts the thread on the first call. A launch while one runs is an OLY_ASSERT.
    void launch(void (*work)(void* context), void* context);
    // Returns once the launched work is done, with the exception it threw (null when none); never throws.
    std::exception_ptr wait() noexcept;
    bool running() const noexcept;
    bool onThisThread() const noexcept;
  };
}
```

- [ ] **Step 1: Write the failing tests** (`add-test-case`, suite `app.simulation_thread`):
  - `"launched work runs on another thread and wait returns after it"`: work stores `std::this_thread::get_id()` and
    `onThisThread()`; after `wait()`, `CHECK(workThread != std::this_thread::get_id())`, `CHECK(insideWork)`,
    `CHECK_FALSE(thread.running())`.
  - `"wait returns the exception the work threw, once"`: work throws `std::runtime_error("step")`; first `wait()` is
    non-null and rethrowing it gives `"step"`; a second `wait()` is null.
  - `"wait without a launch returns null at once"`.
  - `"two launches in a row reuse one thread"`: both record their thread id; equal.
  - `"the destructor waits for work in flight"`: work sleeps 20 ms then sets an `std::atomic<bool>`; destroy the thread
    object; `CHECK(done)`.
- [ ] **Step 2: Run and see them fail.** `./spur test -R '^app\.simulation_thread'`. Expected: build error, no
  `simulation_thread.hpp`.
- [ ] **Step 3: Implement.** One `std::thread`, a `std::mutex` and one `std::condition_variable`; state `idle | work
  pending | stopping`; the work runs inside `try`/`catch (...)` storing `std::current_exception()`.
- [ ] **Step 4: Run.** `./spur test -R '^app\.'` and `./spur tsan-test -R '^app\.simulation_thread'`. Expected: pass,
  TSan clean.
- [ ] **Step 5: Commit.** `feat(app): add the simulation thread primitive`.

### Task 2: Frame resources

**Files:**
- Modify: `engine/runtime/app/include/oly/app/engine.hpp`, `engine/runtime/app/src/engine.cpp`
- Modify: `engine/runtime/app/include/oly/app/access.hpp` (the three parameter fields)
- Modify: `engine/runtime/app/include/oly/app/system_parameters.hpp` (`FrameRes<T>`, `ResolveContext::frameResources`,
  every existing `declare` notes `worldParameter`)
- Test: `engine/runtime/app/tests/frame_resources.cpp` (new suite), `engine/runtime/app/tests/contract_death.cpp`
- Docs: `docs/reference/cpp/engine-and-systems.md`, `docs/explanation/architecture/app.md`, glossary, `CHANGELOG.md`

**Interfaces:**
- Produces:

```cpp
struct Access {
  // ...existing members...
  std::string_view worldParameter; // the first parameter that reaches the World or an engine control; empty when none
  std::string_view frameParameter; // the first FrameRes, Extracted, ExtractInto or LateActions
  std::string_view backSnapshotParameter; // the first ExtractInto

  void noteWorldParameter(std::string_view parameter);
  void noteFrameParameter(std::string_view parameter);
  void noteBackSnapshotParameter(std::string_view parameter);
};

// Engine, public. Before the first frame or between frames, on the frame thread. Not saved, not hashed.
template <class T> T& insertFrameResource(T value); // a second insert of T is an OLY_ASSERT naming T
template <class T> T* tryFrameResource() noexcept;
template <class T> T& frameResource(); // OLY_ASSERT naming T when absent

// A frame resource, T or const T; declared as a read or write of ecs::resourceId<detail::FrameResourceKey<T>>().
template <class T> class FrameRes { public: T& get() const noexcept; T& operator*() const noexcept; T* operator->() const noexcept; };
```

  The store is an `ecs::detail::ResourceStore` owned by the `Engine` (`oly/ecs/resource.hpp:66`), keyed by
  `ecs::resourceId<T>()`, declared before `plugins_` so a plugin's destructor still reaches it. An absent `FrameRes<T>` is
  a registration error like `Res` ("needs frame resource \"T\", which is not inserted").

- [ ] **Step 1: Write the failing tests:**
  - `"a frame resource is found by type and is not a World resource"`: `insertFrameResource(Counter{3})`;
    `CHECK(engine.frameResource<Counter>().value == 3)`, `CHECK(world.tryResource<Counter>() == nullptr)`.
  - `"a Render system reads and writes a frame resource"`: a `Render` system with `FrameRes<Counter>` increments it; after
    3 frames at 1/60 s spacing the value counts the render runs.
  - `"two Render systems writing one frame resource must be ordered"`: unordered → the first `frame` asserts with
    `"conflict"` (death case `frame_resource_conflict`).
  - `"a fixed-step system that takes a frame resource is refused"`: death case `frame_resource_in_fixed_step`, expected
    text `"system \"readSurface\""` and `"FrameRes"`.
- [ ] **Step 2: Run and see them fail.** `./spur test -R '^app\.(frame_resources|contract_death)'`. Expected: build
  errors on `insertFrameResource`.
- [ ] **Step 3: Implement** the store, the parameter, the three `Access` fields (every existing parameter kind that
  reaches the World calls `noteWorldParameter(core::typeName<P>())`), and in `closeRegistration` the check that a
  fixed-step or rebuild system has an empty `frameParameter`: error `"system \"<name>\" of phase \"<phase>\" of the fixed
  step takes \"<parameter>\", which only extraction and render phases may take"`.
- [ ] **Step 4: Run.** `./spur test`. Expected: all pass.
- [ ] **Step 5: Commit.** `feat(app): add frame resources outside the World`.

### Task 3: The extraction schedule and snapshots

**Files:**
- Modify: `engine/runtime/app/include/oly/app/phase.hpp` (`Extraction`, `Extract`, `ScheduleKind::Extraction`)
- Modify: `engine/runtime/app/include/oly/app/detail/schedule_graph.hpp`, `engine/runtime/app/src/schedule_graph.cpp`
  (`SchedulePlan::extractionPhases`; position order rebuild, fixed step, extraction, frame; `scheduleLabel` "the extraction")
- Modify: `engine.hpp`/`engine.cpp` (`addPhase` accepts `Extraction`; built-in `Extract`; `addSnapshot`; the frame order;
  `setWhilePaused` refuses extraction systems; per-buffer ticks)
- Modify: `system_parameters.hpp` (`ExtractInto<T>`, `Extracted<T>`, `RunContext::frontBuffer`, resolve errors)
- Modify: tests that count `Render` runs or list flush phases: `engine/runtime/app/tests/{loop,pause,states,systems,timing,events_loop}.cpp`,
  `plugins/essentials2d/native/tests/transforms.cpp:182`, `plugins/essentials3d/native/tests/transforms.cpp:184`,
  `plugins/physics2d/native/tests/phases.cpp:25`, `games/enxame/tests/check_phase_order.cmake` (add
  `oly::app::Extract` before `oly::app::Render`)
- Test: `engine/runtime/app/tests/extraction.cpp` (new suite), `contract_death.cpp`
- Docs: `docs/reference/cpp/schedule.md`, `engine-and-systems.md`, `app.md`, glossary, `CHANGELOG.md`

**Interfaces:**
- Consumes: `Access::noteFrameParameter`, `noteBackSnapshotParameter` (Task 2).
- Produces:

```cpp
struct Extraction {}; // schedule tag, next to FixedStep, Frame, Rebuild
struct Extract {};    // built-in phase of Extraction
enum class ScheduleKind : uint8_t { FixedStep, Frame, Rebuild, Extraction };

// Engine, public. T default-constructible; before the first frame, once per type (OLY_ASSERT naming T).
template <class T> void addSnapshot();

template <class T> class ExtractInto { public: T& get() const noexcept; T& operator*() const noexcept; T* operator->() const noexcept; };
template <class T> class Extracted { public: const T& get() const noexcept; const T& operator*() const noexcept; const T* operator->() const noexcept; };
```

  Frame order with the pipeline off: fixed steps → extraction phases (with change ticks and a flush each, on the frame
  thread, `pool` null) → swap → render phases. On a frame that only records the time, the same minus the steps.

- [ ] **Step 1: Write the failing tests:**
  - `"Extract runs after the fixed steps and before Render, every frame"`: three systems push their name into a frame
    resource log; after `frame(0)` and `frame(1/60)`: `{"extract", "render", "step", "extract", "render"}`.
  - `"Render reads what Extract wrote in the same frame"`: `Extract` writes `ExtractInto<Total>` = the step count read
    from a `World` resource; a `Render` system copies `Extracted<Total>` into a frame resource; after 4 frames each one
    step apart, the copy equals the `World` value.
  - `"the back instance is two extractions old"`: `Extract` appends its extraction number (1 on `frame(0)`) to
    `ExtractInto<History>`; after the 4th extraction the front holds `{2, 4}` and, after a 5th, `{1, 3, 5}`.
  - `"Changed sees the changes since the last fill of the same buffer"`: an `Extract` system with
    `Query<const Position, Changed<Position>>` counts rows into `ExtractInto<Seen>`; change entity A before frame 2 and
    entity B before frame 3; the extraction of frame 3 sees A and B (its buffer was last filled at frame 1), frame 4 sees B
    only.
  - `"an extraction with no new step still runs"`: frames 1 ms apart launch 0 steps; the extract system still runs and its
    `Changed` count is 0 on the second fill of each buffer.
  - Death cases: `snapshot_added_twice` (`"addSnapshot"`, the type), `snapshot_not_added` (`"needs snapshot"`),
    `extract_while_paused` (`"cannot be whilePaused"`).
- [ ] **Step 2: Run and see them fail.** `./spur test -R '^app\.(extraction|contract_death)'`. Expected: build errors on
  `Extract`.
- [ ] **Step 3: Implement.** Snapshots: one type-erased entry per type (two default-constructed instances and a destroy
  function), one `front_` index. The swap flips `front_` after the extraction phases. Run extraction systems like frame
  systems today (`frameSchedule` path, `pool` null) but with the per-buffer tick of the decisions.
- [ ] **Step 4: Update the tests that change meaning** (the list under Files): a `Render` counter gains one run on the
  time-recording frame; flush lists gain `oly::app::Extract`.
- [ ] **Step 5: Run.** `./spur test`, `./spur native-games-test`. Expected: all pass.
- [ ] **Step 6: Commit.** `feat(app): add the extraction schedule and double-buffered snapshots`.

### Task 4: The host, the inspector and the engine's tests leave the World in render

**Files:**
- Modify: `engine/environments/native/host/src/game.cpp` (insert `Surface` as a frame resource after constructing the
  `Engine`), `src/run.cpp` (`tryFrameResource<Surface>()`), `include/oly/native_host/surface.hpp` (comment: a frame
  resource), `tests/game.cpp` (probe the frame resource), `tests/window.cpp`
- Modify: `plugins/inspector_imgui/native/src/{plugin.cpp,frontend.hpp,frontend.cpp}`,
  `include/oly/inspector_imgui/plugin.hpp`, `tests/overlay.cpp`
- Modify: every `engine/runtime/app/tests/*.cpp` `Render` system that takes a `World` parameter: move the read to an
  `Extract` system, or the whole system to `Extract` when it only observes order
- Modify: `engine/runtime/capi/include/oly/capi/engine_api.h`, `engine/runtime/capi/src/engine_api.cpp` (`builtInPhase`
  5 = `Extract`, `BuiltInPhaseCount = 6`, message `"phase=<phase> out of range (0..5)"`), `engine/runtime/capi/tests/engine_api.cpp`
- Modify: `engine/environments/web/clients/typescript/core/src/engine.ts` (`Phase.Extract: 5`),
  `engine/testing/tests/wasm/events.test.ts` (emit from `Phase.Extract`), `engine/testing/tests/wasm/engine_pause.test.ts`
  (only where a render system reads the world), `templates/game/web/web/src/gameplay.ts` (`draw` in `Phase.Extract`: a
  script system takes the `World`, so it cannot be a render system)
- Docs: `docs/reference/native-host.md`, `docs/reference/plugins/` page of `inspector_imgui`, `docs/reference/c-api.md`,
  `docs/reference/typescript/`, `docs/reference/game-template.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: `insertFrameResource`, `tryFrameResource`, `FrameRes` (Task 2); `app::Extract` (Task 3).
- Produces: `native_host::Surface` is a frame resource, never a `World` resource. `inspector_imgui` registers
  `inspector_imgui.buildPanel` in `app::Extract` and `inspector_imgui.drawOverlay` in `Overlay`, both taking
  `FrameRes<const detail::FrontendHandle>`; `buildPanel` also takes `const StepInfo&` and `ecs::World&`. C API phase 5
  and TypeScript `Phase.Extract` are `app::Extract`.

- [ ] **Step 1: Change the tests first.** `engine/environments/native/host/tests/game.cpp`: the probe plugin finds
  `Surface` through `engine.tryFrameResource<native_host::Surface>()` and `CHECK(world.tryResource<Surface>() == nullptr)`.
  `plugins/inspector_imgui/native/tests/overlay.cpp`: its existing field-edit test stays as is (design §8.4 "the
  inspector still edits a field").
- [ ] **Step 2: Run and see them fail.** `./spur test -R '^(native_host|inspector_imgui)\.'`. Expected: the probe fails.
- [ ] **Step 3: Implement** the host and inspector changes of the decisions. `Frontend::draw` becomes `build` + `submit`;
  the `Frontend` takes the `Surface&` found in frame resources.
- [ ] **Step 4: Move the engine tests' render reads** to `Extract`. Each test keeps its assertion; only the phase of the
  `World` read moves.
- [ ] **Step 5: C API and TypeScript.** Add `"a script system in Extract reads the World"` to
  `engine/runtime/capi/tests/engine_api.cpp`, then phase 5, `Phase.Extract`, the two wasm tests and the web template.
- [ ] **Step 6: Run.** `./spur test`, `./spur games-test`, `./spur consumer-test`. Expected: all pass, the overlay test
  included.
- [ ] **Step 7: Commit.** `refactor(native_host,inspector_imgui,capi,ts): leave the World out of render systems`.

### Task 5: The template and the Enxame draw from snapshots

**Files:**
- Create: `games/enxame/native/draw_snapshot.hpp`, `games/enxame/native/draw_snapshot.cpp`
- Modify: `games/enxame/desktop/window_game.cpp` (draw from `Extracted<DrawSnapshot>` and `FrameRes<const Surface>`),
  `games/enxame/cmake/game.cmake` (source lists)
- Modify: `templates/game/native/desktop/main.cpp` (a `PlayerSnapshot` snapshot, an extract and a draw system; the
  `Renderer` `World` resource goes, the draw takes `FrameRes<const native_host::Surface>`)
- Test: `games/enxame/tests/unit.cpp` (the extraction)
- Docs: `docs/reference/game-template.md`

**Interfaces:**
- Consumes: `addSnapshot`, `ExtractInto`, `Extracted`, `FrameRes` (Tasks 2–3).
- Produces (`games/enxame/native/draw_snapshot.hpp`, namespace `enxame`):

```cpp
struct Color { uint8_t red; uint8_t green; uint8_t blue; };
struct Sprite { float x; float y; float size; Color color; };
struct DrawSnapshot {
  std::vector<Sprite> sprites;
  std::vector<TilePosition> blockedTiles;
  TilePosition base;
  float tileSize = 0.0f;
  bool mapFilled = false;
  oly::camera2d::Camera camera{}; // until Task 9 replaces it with the late camera
};

// Adds the DrawSnapshot and the systems extractSprites and, when the World holds a TileMap, extractMap, in app::Extract.
void addDrawExtraction(oly::app::Engine& engine);
```

  `extractSprites` takes the eight `Query<const WorldTransform, With<Tag>>` of today's `drawEntities` and keeps its
  colors and sizes (`window_game.cpp:22-29`, `:94-101`), in that order.

- [ ] **Step 1: Write the failing test** in `games/enxame/tests/unit.cpp`: `"the draw snapshot holds one sprite per
  drawn entity"`: S1 at size 100, one frame after the time-recording one; the front `DrawSnapshot` (read through a
  `Render` test system into a frame resource) has `sprites.size()` equal to the enemy and turret counts of the `World`,
  and the first enemy sprite has size `4.0f` and color `{220, 60, 60}`.
- [ ] **Step 2: Run and see it fail.** `./spur native-games-test -R '^enxame\.unit'`. Expected: build error.
- [ ] **Step 3: Implement** `draw_snapshot.cpp` (`extractSprites` also copies `Res<const camera2d::Camera>` into
  `DrawSnapshot::camera`), then rewrite `drawMap` and `drawEntities` to read only `Extracted<DrawSnapshot>` and
  `FrameRes<const native_host::Surface>`.
- [ ] **Step 4: Run.** `./spur native-games-test`, `./spur consumer-test`. Expected: all pass;
  `enxame --frames 120` (window build, `SDL_VIDEO_DRIVER=dummy`) exits 0.
- [ ] **Step 5: Commit.** `refactor(enxame,template): draw from a snapshot`.

### Task 6: Render phases refuse the World

**Files:**
- Modify: `engine.cpp` (`closeRegistration` checks; `runRenderPhase` without ticks, output or flush; copies at the
  synchronization point), `engine.hpp` (`renderStep_`, `renderMachineStates_`; `runsIn` takes the machine states it reads)
- Modify: `system_parameters.hpp` (`StepInfo::launchedSteps`)
- Test: `engine/runtime/app/tests/extraction.cpp`, `contract_death.cpp`
- Docs: `docs/reference/cpp/schedule.md` (what a render phase may take), `docs/reference/errors.md` if it lists
  registration errors, `CHANGELOG.md` (breaking: a `World` parameter in `Render` is refused)

**Interfaces:**
- Consumes: the `Access` fields (Task 2), extraction phases (Task 3).
- Produces: `StepInfo { double time; float fixedDeltaTime; float interpolation; bool paused; const detail::MachineStates*
  machines; uint32_t launchedSteps = 0; }`. Error text for a render phase: `"system \"<name>\" of phase \"<phase>\" of the
  frame takes \"<parameter>\", which reaches the World; a render phase takes snapshots, frame resources, StepInfo and
  LateActions"`; for `ExtractInto`: `"... takes \"<parameter>\", which only an extraction phase may write"`.

- [ ] **Step 1: Write the failing tests:**
  - Death cases (`add-test-case`): `query_in_render` (expects `"system \"draw\""`, `"Query"`), `resource_in_render`
    (`Res<const ActionMap>`), `commands_in_render`, `back_snapshot_in_render`, and
    `frame_parameter_in_plugin_fixed_phase`: a system with `FrameRes<Counter>` added to `LatePhase` before
    `addPhase<LatePhase>(FixedStep{})` declares it; expects `"LatePhase"`, `"FrameRes"`.
  - `"a render phase sees the state conditions of the synchronization point"`: a `Render` system restricted to state
    `Menu.Open` runs in the frame whose extraction saw `Open`, even when a step of that frame closed it before the render.
- [ ] **Step 2: Run and see them fail.** `./spur test -R '^app\.(extraction|contract_death)'`. Expected: the death cases
  do not die.
- [ ] **Step 3: Implement** the checks, `runRenderPhase` (timing slots still filled; `FlushTiming` 0 ns) and the copies
  taken after the swap: `renderStep_` from `time()`, `fixedDeltaTime_`, the interpolation, `pauseRequest_.requested()`;
  `renderMachineStates_ = machineStates_` (capacity kept).
- [ ] **Step 4: Run.** `./spur test`, `./spur native-games-test`. Expected: all pass (Tasks 4–5 already moved every
  render read).
- [ ] **Step 5: Commit.** `feat(app): refuse World access in render phases`.

### Task 7: Host input queue, late actions and the wait call

**Files:**
- Create: `engine/runtime/input/include/oly/input/input_queue.hpp`, `engine/runtime/input/src/input_queue.cpp`
- Modify: `engine/runtime/input/CMakeLists.txt`; `engine.hpp`/`engine.cpp` (`hostInput()`, `lateActions_`,
  `waitForSimulation()` as a no-op until Task 8, the waits of the decisions); `system_parameters.hpp` (`LateActions`,
  `RunContext::lateActions`)
- Modify: `engine/environments/native/host/src/input_translation.cpp` (`engine.hostInput()`)
- Test: `engine/runtime/input/tests/input_queue.cpp` (new suite), `engine/runtime/app/tests/actions.cpp`
- Docs: `docs/reference/cpp/input.md`, `engine-and-systems.md`, `docs/reference/native-host.md`, `CHANGELOG.md`

**Interfaces:**
- Produces:

```cpp
namespace oly::input {
  // Host input recorded on the frame thread and replayed into an ActionMap at the synchronization point.
  class InputQueue {
   public:
    void buttonDown(PhysicalButton button);
    void buttonUp(PhysicalButton button);
    void pointerMove(float x, float y);
    void applyTo(ActionMap& actions); // in arrival order, then empties the queue
    bool empty() const noexcept;
  };
}

// Engine, public.
input::InputQueue& hostInput() noexcept;
void waitForSimulation() noexcept;

// A render or extraction parameter: the action state the steps launched this frame read.
class LateActions { public: const input::ActionMap& operator*() const noexcept; const input::ActionMap* operator->() const noexcept; };
```

- [ ] **Step 1: Write the failing tests:**
  - `input.input_queue`: `"applyTo replays in arrival order"`: down A, up A, down A → after `applyTo` and `capture`,
    A is `held` and `pressed`; the queue is `empty()`.
  - `app.actions`: `"host input reaches the step as direct input does"`: two engines on two worlds, one fed by
    `actions().buttonDown(Key::D)`, the other by `hostInput().buttonDown(Key::D)`, before the same frame; a step system
    records `axis2d(pan)`; equal records.
  - `app.actions`: `"LateActions holds what the launched steps read"`: a `Render` system copies `LateActions->button(fire)`
    into a frame resource; a step system copies `Res<const ActionMap>->button(fire)` into a `World` resource; after
    `hostInput().buttonDown` and one frame, the two `ButtonState` are equal (`pressed` and `held` true).
- [ ] **Step 2: Run and see them fail.** `./spur test -R '^(input|app)\.(input_queue|actions)'`. Expected: build errors.
- [ ] **Step 3: Implement.** The `Engine` applies the queue at the start of `frame`, then
  `lateActions_ = actions_; lateActions_.capture();`. Add `waitForSimulation()` to each call listed in the decisions.
- [ ] **Step 4: Run.** `./spur test`. Expected: all pass.
- [ ] **Step 5: Commit.** `feat(app,input): queue host input and expose the late action state`.

### Task 8: The pipeline

**Files:**
- Modify: `engine.hpp`/`engine.cpp` (`EngineConfig::pipelined`; the frame of design §6.3; recovery; destructor joins
  first; published timings; `frameTiming()`), `engine/runtime/app/include/oly/app/timing.hpp` (`FrameTiming`; the
  `thread` comment)
- Test: `engine/runtime/app/tests/pipeline.cpp` (new suite), `recovery.cpp`, `timing.cpp`, `contract_death.cpp`
- Docs: `engine-and-systems.md` (the `World` contract between frames, design §6.4), `docs/explanation/architecture/app.md`
  and `jobs.md` (who calls the pool), glossary, `CHANGELOG.md`

**Interfaces:**
- Consumes: `detail::SimulationThread` (Task 1), the frame order and copies (Tasks 3, 6), the queue and waits (Task 7).
- Produces:

```cpp
struct EngineConfig {
  // ...existing members...
  // Runs the fixed steps of the next frame on a simulation thread while this frame's render phases run; one frame of
  // latency. Needs threads: OLY_ASSERT on a build without them.
  bool pipelined = false;
};

// Bounds of one frame on the setTimingEnabled clock. steps..: the steps run in this frame (pipeline off) or joined at its
// start (pipeline on); zero when there were none.
struct FrameTiming {
  uint32_t steps;
  uint64_t stepsStartNanoseconds;
  uint64_t stepsEndNanoseconds;
  uint64_t extractStartNanoseconds;
  uint64_t extractEndNanoseconds;
  uint64_t renderStartNanoseconds;
  uint64_t renderEndNanoseconds;
};

const FrameTiming& frameTiming() const noexcept; // Engine, public; zeros while timing is off
```

  Pipelined frame k: `if (inFrame_) recover` → join (`wait()`; an exception sets `inFrame_ = true` and is rethrown) →
  apply the queue, late actions → extraction phases, swap, copies → step count from `now` (frame thread owns
  `accumulator_`, `lastTime_`) → if n > 0, launch a work that runs `runFixedStep()` n times → render phases with
  `launchedSteps = n` → return. The interpolation computed at launch is stored and becomes the render interpolation of
  frame k+1. The destructor calls `waitForSimulation()` before anything else.

- [ ] **Step 1: Write the failing tests** (`app.pipeline`; a toy world: 64 entities with `Position`/`Velocity`, an
  integrating step system, a step system that reacts to an action):
  - `"the pipeline gives the same World as the sequential mode"`: two engines, `pipelined` false and true, on 1 and 4
    threads; 200 frames at uneven times (1/60, 1/30, 1 ms), the same `hostInput()` presses at frames 10 and 50; after each
    frame `waitForSimulation()`, then a per-frame hash of the positions; equal traces.
  - `"render runs while the steps run"`: a step system spins on an `std::atomic<bool>` until set or 2 s pass; a `Render`
    system sets it. The step system records whether it was set; `CHECK(sawRender)` from frame 3 on.
  - `"an exception on the simulation thread reaches the next frame, and the one after recovers"`: a step system throws
    once; `CHECK_THROWS(engine.frame(t2))`; `engine.frame(t3)` does not throw; later steps run.
  - `"the Engine destroyed while steps run joins them"`: a step sleeps 20 ms; destroy right after `frame`; no crash;
    TSan clean.
  - `"engine calls from inside a step do not wait for themselves"`: a handler calls `engine.world()` and
    `engine.requestState(...)`; frames complete.
  - `"setHidden while steps run waits, then releases the buttons"`.
  - `"the timings read between frames are the steps the previous frame launched"`: timing on, pipelined; after frame
    k+1, `frameTiming().steps` equals the steps frame k launched and `systemTimings()` of the step systems have `ran`.
- [ ] **Step 2: Run and see them fail.** `./spur test -R '^app\.pipeline'`. Expected: build error, no `pipelined`.
- [ ] **Step 3: Implement** the frame, the recovery, the waits' body (`SimulationThread::wait`, keeping the exception),
  the publication of timings, `FrameTiming`, and in the constructor
  `OLY_ASSERT(!config.pipelined || OLY_HAS_THREADS == 1, "Engine: pipelined needs threads, which this build lacks")`.
- [ ] **Step 4: Run.** `./spur test`, `./spur tsan-test`, `./spur windows-test`. Expected: all pass, TSan clean.
- [ ] **Step 5: Commit.** `feat(app): run the fixed steps on a simulation thread while the frame renders`.

### Task 9: The late camera, and the Enxame window pipelined

**Files:**
- Modify: `plugins/camera2d/native/include/oly/camera2d/plugin.hpp`, `plugins/camera2d/native/src/plugin.cpp`
- Modify: `games/enxame/desktop/window_game.cpp` (read `FrameRes<const camera2d::LateCamera>`; drop
  `DrawSnapshot::camera` of Task 5), `games/enxame/desktop/main.cpp` or `EnxameGame`'s config (`pipelined = true`)
- Test: `plugins/camera2d/native/tests/camera.cpp`
- Docs: `docs/reference/plugins/` page of `camera2d`, `CHANGELOG.md`

**Interfaces:**
- Consumes: `addSnapshot`, `Extracted`, `FrameRes`, `LateActions`, `StepInfo::launchedSteps` (Tasks 3, 6–8).
- Produces (namespace `oly::camera2d`):

```cpp
struct CameraInput {
  input::Vector2 pan;
  bool zoomIn;
  bool zoomOut;
};

struct ExtractedCamera { Camera camera; };
struct LateCamera { Camera camera; };
struct LateView {}; // render phase, before app::Render

Camera advanceCamera(Camera camera, CameraInput input, float deltaTime);
```

  `moveCamera` becomes `*camera = advanceCamera(*camera, inputOf(*actionMap), step.fixedDeltaTime)`. `extractCamera` in
  `app::Extract`; `advanceLateCamera` in `LateView`: from `Extracted<ExtractedCamera>`, applies `advanceCamera`
  `step.launchedSteps` times with `inputOf(*lateActions)` unless `step.paused`, writes `FrameRes<LateCamera>`.

- [ ] **Step 1: Write the failing tests:**
  - `"the late camera equals the camera the next frame extracts, bit for bit"`: pipelined engine, `D` and `E` held
    through `hostInput()`; 30 frames at uneven spacing (0 to 3 steps each). A `Render` system after `LateView` stores
    `LateCamera` of frame k; an `Extract` system stores the `World`'s `Camera` at frame k+1;
    `CHECK(std::memcmp(&late[k], &extracted[k + 1], sizeof(Camera)) == 0)` for every k.
  - `"without the pipeline the late camera is the extracted one"`: `launchedSteps` is 0; equal to `Camera` every frame.
  - The existing four tests keep passing unchanged.
- [ ] **Step 2: Run and see them fail.** `./spur test -R '^camera2d\.'`. Expected: build errors on `LateCamera`.
- [ ] **Step 3: Implement** the plugin changes, then the Enxame window: `drawMap` culls `blockedTiles` by the late
  camera; both draws use `LateCamera`.
- [ ] **Step 4: Run.** `./spur test`, `./spur native-games-test`. Expected: all pass. Manual: the window build runs
  pipelined, the view pans with no visible jump (note it in the commit body).
- [ ] **Step 5: Commit.** `feat(camera2d): publish a late camera from the newest input`.

### Task 10: C API: the pipelined option and the wait call

**Files:**
- Modify: `engine/runtime/capi/include/oly/capi/engine_api.h`, `engine/runtime/capi/src/engine_api.cpp`
  (`olyEngineCreate` trailing `int32_t pipelined`; `olyEngineWaitForSimulation`)
- Modify: every `olyEngineCreate` caller: `engine/environments/web/clients/typescript/core/src/` (passes 0),
  `engine/runtime/capi/tests/*`, `foreign_client.c`
- Test: `engine/runtime/capi/tests/engine_api.cpp`, `contract_death.cpp`
- Docs: `docs/reference/c-api.md`, `CHANGELOG.md` (breaking: `olyEngineCreate` signature)

**Interfaces:**
- Consumes: `EngineConfig::pipelined`, `waitForSimulation` (Tasks 7–8).
- Produces: `OLY_API OlyEngine* olyEngineCreate(double fixedHz, uint32_t maxStepsPerFrame, uint32_t maxEventRounds,
  uint32_t threadCount, uint32_t archetypeIdleCollections, int32_t pipelined);`,
  `OLY_API void olyEngineWaitForSimulation(OlyEngine* engine);`.

- [ ] **Step 1: Write the failing tests:** death case `script_system_in_render` (expects `"Render"`,
  `"reaches the World"`); `"a pipelined engine created through the C API runs and waits"` (native only: 10 frames, then
  `olyEngineWaitForSimulation` and a `World` read through the C API equal to a sequential engine's).
- [ ] **Step 2: Run and see them fail.** `./spur test -R '^capi\.'`. Expected: build errors.
- [ ] **Step 3: Implement**, then update the callers.
- [ ] **Step 4: Run.** `./spur test`, `./spur games-test`, `./spur consumer-test`. Expected: all pass.
- [ ] **Step 5: Commit.** `feat(capi): expose the pipelined option and the wait call`.

### Task 11: The harness: pipeline, CPU render workload, overlap record

**Files:**
- Create: `games/enxame/native/render_workload.hpp`, `games/enxame/native/render_workload.cpp`
- Modify: `games/enxame/native/command_line.{hpp,cpp}` (`--pipelined`, `--render-workload`), `headless.cpp` (config;
  `hostInput()` for S5's clicks; `waitForSimulation()` before each `World` read: hash, hash trace, S3 toggles, S8 waves,
  streaming records, save; the overlap record), `games/enxame/cmake/game.cmake` (sources; tests below)
- Modify: `games/enxame/compare/summarize.py` and `test_summarize.py` if they reject unknown JSON keys
- Docs: `docs/reference/benchmarks/enxame/README.md` (the workload, frozen here), `docs/reference/cli.md` if it lists
  the harness options

**Interfaces:**
- Consumes: `DrawSnapshot`, `addDrawExtraction` (Task 5), `FrameTiming`, `pipelined`, `hostInput`, `waitForSimulation`
  (Tasks 7–8).
- Produces: `void addRenderWorkload(oly::app::Engine& engine, uint32_t expectedSprites);` (snapshot extraction plus
  `writeVertices` in `app::Render`; the `VertexBuffer` reserved for `4 * expectedSprites` vertices). With `--timing`, the
  JSON gains `"frames": { "count": N, "overlapping": M, "periodP50": ..., "periodP99": ..., "extractP50": ..., "renderP50": ... }`:
  frame k overlaps when `[renderStart, renderEnd]` of frame k intersects `[stepsStart, stepsEnd]` of frame k+1; the period
  is the time from one `frame` call to the next.

- [ ] **Step 1: Add the failing tests** in `game.cmake`: `enxame_check_hash(S5_pipelined S5 ${enxameS5Hash} ... --threads 1 --pipelined)`,
  `S5_pipelined_threads8`, `S1_pipelined` (`0xa32813f53bc7a507`, `--render-workload --pipelined`), and a hash-trace test
  that runs S5 for 300 steps with and without `--pipelined` and compares the two traces (`check_hash_trace.cmake`).
- [ ] **Step 2: Run and see them fail.** `./spur native-games-test -R 'pipelined'`. Expected: `unknown option --pipelined`.
- [ ] **Step 3: Implement** the options, the waits, the workload and the record.
- [ ] **Step 4: Run.** `./spur native-games-test`, `./spur tsan-test`, `./spur games-test` (web S5 unchanged).
  Expected: all pass; `enxame.hash.S5*` and `enxame.web.hash.S5` hold `0x21c16d888746fd84`.
- [ ] **Step 5: Commit.** `feat(enxame): run the harness pipelined with a CPU render workload`.

### Task 12: The gate, and the phase's records

**Files:**
- Modify: `docs/reference/benchmarks/enxame/README.md` (phase 6a section), new JSON records in that folder
- Modify: `docs/reference/limits.md` (`drawing (render2d) | 6` becomes `6b`; the web has no pipeline; the late camera
  does not see a pause requested inside the launched steps)
- Modify: `CHANGELOG.md`

- [ ] **Step 1: Overlap (design §8.1).** Release build, S1 at 100 000, `--render-workload --timing`, 10 repetitions with
  `--pipelined` and 10 without (`compare.sh --single` with the options passed through, or the script's own run loop if it
  cannot: then add the pass-through in this task). Expected: `overlapping == count - 2` in every pipelined run. Record the
  period ratio pipelined / sequential with no target (rule 4). If a frame does not overlap, stop and report.
- [ ] **Step 2: No regression (design §8.2).** `sh games/enxame/compare/compare.sh 5eec212 <head>`, and with
  `ENXAME_THREADS=8`. Expected: S1's ratio within the one already in force in the README; record the extraction time of
  Step 1 on its own.
- [ ] **Step 3: Determinism (design §8.3).** `./spur native-games-test -R 'enxame\.hash\.S5'`, `./spur games-test -R
  'enxame\.web\.hash\.S5'`. Expected: all equal `0x21c16d888746fd84`.
- [ ] **Step 4: Write the records and `limits.md`.** `./spur dev python3 tools/check_links.py`. Expected: no broken link.
- [ ] **Step 5: Full check.** `./spur test`, `./spur tsan-test`, `./spur games-test`, `./spur native-games-test`,
  `./spur windows-test`, `./spur consumer-test`, `./spur format-check`. Expected: all pass.
- [ ] **Step 6: Commit.** `docs(benchmarks): record phase 6a, steps overlap the render`.
