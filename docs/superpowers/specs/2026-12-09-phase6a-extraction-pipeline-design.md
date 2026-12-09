# Oly — phase 6a: extraction and the simulation/render pipeline — design

Date: 2026-12-09. Written on `feature/engine-AAA` at `2fe0cbd`, after phase 5 closed. First half of phase 6 of
`2026-11-24-aaa-roadmap-design.md` (called *the roadmap* below). Its gate is the first half of row 15 of the roadmap's
acceptance matrix: step N+1 simulates while step N renders.

Marking as in the roadmap: **[user decision]**, **[author decision]**, **[fact]**, **[inference]**, **[hypothesis]**.

## 1. Intent

Today a frame simulates and then draws, on one thread, in sequence: `native_host::run` calls `Engine::frame`, which runs
the fixed steps and then the `Render` phase, and the host presents (`engine/environments/native/host/src/run.cpp`,
`engine/runtime/app/src/engine.cpp`, `Engine::frame`) **[fact]**. Render systems read the `World` directly: the Enxame
draws with `Query<const WorldTransform, With<Tag>>` and `SDL_Renderer` (`games/enxame/desktop/window_game.cpp`)
**[fact]**. A frame costs simulation plus drawing.

Phase 6a separates them. At a short synchronization point, extraction systems copy what drawing needs from the `World`
into a snapshot that lives outside it. Render systems read only the snapshot. With that, the next frame's fixed steps run
on another thread while the frame thread draws, and a frame costs about the larger of the two instead of their sum.

The price is one frame of input latency with vsync (about 16.6 ms at 60 Hz) **[inference]**. Unreal (`r.OneFrameThreadLag`),
Unity's render thread and Bevy's `PipelinedRenderingPlugin` pay the same frame **[fact, from the author's knowledge, not
checked in their docs for this spec]**. Oly hides it the same two ways (§6.3, §6.5).

## 2. Scope: this phase splits roadmap phase 6

**[user decision]** Phase 6 becomes two phases:

- **6a (this one):** the snapshot, the `Extract` phase, the pipeline, the late camera. The Enxame still draws with
  `SDL_Renderer`, from the snapshot.
- **6b:** `render2d` over SDL3's GPU API (atlas, sprites, chunks, only the changed chunks re-sent), the native host's
  window and `Surface` on the GPU device, `inspector_imgui` on the GPU backend. It owns the second half of row 15.

Why 6a first: the snapshot contract and who owns the threads are expensive to reverse; `render2d` is a plugin on top of
them, written once against the snapshot instead of against the `World` and then rewritten.

`docs/reference/limits.md` gets the 6b row and the web limits of §7; the roadmap is not rewritten (`docs/superpowers/README.md`).

## 3. Goals, non-goals, anti-goals

Goals:

- A generic extraction mechanism in `app`: a game or plugin registers a snapshot type; `Extract` systems write it; render
  systems read it.
- An optional pipeline, chosen per game, that runs the fixed steps of frame k+1 on a simulation thread while the frame
  thread runs the render phases of frame k.
- The Enxame on the pipeline, with the overlap measured in S1, its step not worse than phase 0 and its replay hash
  unchanged.

Non-goals:

- Any GPU work, `render2d`, sprites, the atlas on screen, incremental chunk upload: 6b.
- The pipeline on `web` (no pthreads build yet; roadmap risk "Threads on `web`") and in the TypeScript client.
- Interpolation of positions between steps. Render systems keep receiving the interpolation factor (§6.2); using it stays
  the game's choice, as today.

Anti-goals:

- A 2D type or rule in `core`, `ecs`, `app`, `input` or `capi` (roadmap rule 1). The snapshot mechanism knows a type and two
  buffers, never positions, sprites or cameras.
- A change in `table`, `archetype`, `query*`, `command_buffer` or `world` to hold the double buffer (approach B, §5).
- The pipeline changing a replay: the `World` hash of S5 differs between pipeline on and off.
- A render system that reads or writes the `World` while the simulation thread runs.

## 4. Constraints

- **[fact]** SDL3 requires window events and `SDL_Renderer` calls on the main thread. The simulation leaves it; the frame
  thread stays the caller of `frame`.
- **[fact]** `core::JobPool` is fork-join: `run(Job&)` returns when the job is done, and the calling thread works on it
  (`engine/runtime/core/include/oly/core/job_pool.hpp`). It has no fire-and-forget task, so the simulation thread is a
  thread of its own that calls into the pool like the frame thread does today.
- **[fact]** `EngineConfig::threadCount` counts the threads that run a phase's systems, the calling one included
  (`engine.hpp`, `EngineConfig`).
- **[fact]** `SystemTiming::thread` is "the pool thread that ran the system (0 is the frame thread)"
  (`engine/runtime/app/include/oly/app/timing.hpp`). With the pipeline, fixed steps no longer run on the frame thread.
- **[fact]** Change detection is per column of a table: `Changed<T>` keeps a table whose column changed since the
  system's `lastRun` tick (`engine/runtime/ecs/include/oly/ecs/query.hpp`).
- **[fact]** `inspector_imgui` reads and writes the `World` in its `Overlay` phase, a `Frame` phase after `Render`
  (`plugins/inspector_imgui/native/src/plugin.cpp:37`, `frontend.cpp`).
- **[fact]** `camera2d::moveCamera` moves the `Camera` resource in `Update` from `pan`, `zoomIn` and `zoomOut`
  (`plugins/camera2d/native/src/`).
- **[fact]** The template game's `draw` and the Enxame's `drawMap` and `drawEntities` read the `World` in `Render`
  (`templates/game/native/desktop/main.cpp`, `games/enxame/desktop/window_game.cpp`).
- Roadmap rules 1–7 hold. `CLAUDE.md`'s rules hold: `docs/` and `CHANGELOG.md` `## Unreleased` change with the public
  API; a change to `world` or `query*` keeps `checkInvariants` covering it and goes through `spec-conformance-reviewer`
  and `perf-reviewer`.

## 5. Approaches

**Split of phase 6.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | 6a: snapshot and pipeline, drawn with `SDL_Renderer`; 6b: `render2d` on the GPU | the expensive contract closes first; `render2d` written once | **chosen [user decision]** |
| B | one phase | one large plan; row 15 checkable only at the end | rejected |
| C | `render2d` first, against the `World`; extraction after | a new image early; `render2d` rewritten against the snapshot | rejected |

**How render reads a consistent state while the simulation writes.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | an `Extract` phase at the synchronization point copies from the `World` into a double-buffered snapshot outside it; render phases read only the snapshot | one copy per frame, incremental through `Changed<T>`; the `World` is unchanged; the same contract serves 3D | **chosen [user decision]** |
| B | marked components keep the previous step's copy inside the `World` | no copy step; new invariants in `table`/`archetype`, double memory for those columns, render layout tied to components | rejected |
| C | simulation and render stay on one thread; only the GPU overlaps | almost no change; with `SDL_Renderer` drawing is CPU work, so nothing really overlaps and row 15 holds only in a weak reading | rejected |

**Latency.**

| | Approach | Verdict |
|---|---|---|
| A | pipeline optional per game, and the camera read late from the newest input | **chosen [user decision]** |
| B | optional, no late reading | rejected: with the pipeline on the camera lags a frame |
| C | always on | rejected: every game pays the frame |

**Who owns the simulation thread.**

| | Approach | Verdict |
|---|---|---|
| A | the engine: `frame(now)` stays one call; with the pipeline on it joins the running simulation, extracts, launches the steps and runs the render phases on the caller's thread | **chosen [user decision]**: hosts, C API and TS barely change |
| B | the host: the engine exposes simulate, extract and render calls | rejected: every host reimplements the pipeline and the order becomes the caller's contract |

## 6. The design

### 6.1 Snapshots

- A snapshot type is any default-constructible C++ type a plugin or game owns. It registers it with the engine before the
  first frame (`engine.addSnapshot<T>()` or the name the builder picks). The engine holds two instances of it: the
  *front* one, which render systems read, and the *back* one, which extraction writes.
- Two new system parameters: one that gives an `Extract` system the back instance (mutable), one that gives a render
  system the front instance (`const`). They enter the declared-access conflict graph like resources **[author decision]**.
- The engine swaps front and back after `Extract` and before the render phases. Nothing is copied by the swap.
- **Incremental extraction [author decision].** The back instance is two extractions old: what the previous extraction
  wrote went to the other instance. So an `Extract` system that reads `Changed<T>` sees the changes since the last
  extraction that wrote *the same instance*: the engine keeps one `lastRun` tick per buffer for `Extract` systems and
  passes the one that matches the back instance. A snapshot that rewrites everything each frame does not care; 6b's
  chunks need it. If the builder finds the per-buffer tick touches `query*` or `world`, the `CLAUDE.md` review rule applies.

### 6.2 Phases

- A new built-in schedule kind for extraction **[author decision]**: `Extract` phases run in the frame, at the
  synchronization point, with full `World` access (queries, resources, commands) and write access to back snapshots.
  `Extract` is the built-in phase; a plugin may add its own extract phases with `before`/`after` as today.
- `Render` and every other `Frame` phase become render phases: registration refuses in them any parameter that reaches
  the `World` (a `Query`, a `Res` of a `World` resource, commands) with an `OLY_ASSERT` that names the system and the
  parameter **[author decision]**. They may take front snapshots, frame resources (§6.7), `StepInfo` (with the
  interpolation factor of the extracted frame) and the late input of §6.5.
- `Extract` and render phases run on the frame thread only, as `Frame` phases do today (`RunContext::pool` is null for
  them, `engine.cpp`) **[author decision]**. Only the simulation thread calls into the `JobPool`, so the pool keeps one
  outside caller and `threadCount` keeps its meaning.
- This holds with the pipeline off too, so a game written in sequential mode works when it turns the pipeline on.
- Migration in this phase: the template game, the Enxame and the engine's tests move their `Render` systems to an
  extraction plus a render system. `inspector_imgui` per §6.6.

### 6.3 The frame

`EngineConfig` gets `pipelined` (or the name the builder picks), off by default **[user decision]**. The Enxame turns it
on in its window build and in the headless harness when a scenario asks for it.

Pipeline off (sequential, also `web` and the determinism tests): `frame(now)` = fixed steps → `Extract` → swap → render
phases. Same thread, same order as today plus the extraction.

Pipeline on, frame k:

1. Join the simulation thread (the steps launched by frame k−1). An exception it threw is rethrown here, and the next
   `frame` recovers as `recoverFromInterruptedFrame` does today.
2. Apply the host input queued since the last synchronization (§6.4).
3. `Extract` on the frame thread, then swap.
4. Compute this frame's step count from `now` exactly as today, and launch those steps on the simulation thread.
5. Run the render phases on the frame thread, on the front snapshot.
6. Return; the host presents. The steps keep running.

The first frame only records the time, as today; it still extracts the initial `World`, so the first image is not empty
**[author decision]**. On screen, frame k shows the state after the steps launched in frame k−1.

The simulation thread is one `std::thread` the engine starts on the first pipelined frame and stops in its destructor
**[author decision]**. It runs the fixed steps exactly as the frame thread runs them today, calling into the `JobPool`
for the parallel systems; it is the pool's only outside caller (§6.2).

### 6.4 The `World` and input outside the synchronization point

- With the pipeline on, after `frame` returns the simulation thread owns the `World`. Every `Engine` call that reads or
  writes the `World`, its resources, the save, `setHidden`, pause and state requests, joins the running simulation first
  **[author decision]**. Their cost is a wait only when they are called.
- The `World` stays owned by the caller, as today (`Engine` is built over a `World&`). So `Engine` gets one public call
  that waits for the running simulation and returns (the name is the builder's), and `world()` makes the same wait. The
  contract, in the docs: with the pipeline on, a caller reads or writes its `World` between two `frame` calls only after
  that wait **[author decision]**. The headless harness waits before each hash, measurement and save; the native host
  needs no wait, because it reaches the `Surface` through the frame resources (§6.7), not through the `World`. The C API
  gets the same wait call.
- Host input (`actions()` presses, releases, axes) goes to a queue owned by the frame thread and is applied at step 2 of
  §6.3. With the pipeline off it is applied at the start of `frame`, so both modes give each step the same input
  **[inference]**: S5's hash must show it (§8).

### 6.5 Late camera

- The engine keeps a frame-thread view of the newest action state, fed by the host input as it arrives, and a render
  system may read it (`LateActions` or the name the builder picks) **[author decision]**. The simulation never reads it.
- `camera2d` extracts its `Camera` into a camera snapshot. Its render-side camera is the extracted one advanced by the
  `n` fixed steps the frame just launched (§6.3, step 4), each of `dt`, with the action state the simulation sees in
  them: the queued input applied at step 2 does not change during those steps. So the late camera equals the camera the
  simulation will extract next frame, exactly, and the view does not jump **[author decision]**. The movement rule is
  one pure function of (camera, `pan`, `zoomIn`, `zoomOut`, `dt`) that `moveCamera` and the late camera both call.
- The engine gives render systems the number of steps launched this frame and `dt`, next to `StepInfo`. With the
  pipeline off, `n` is 0: the extracted camera is already current.
- `camera2d` publishes the late camera as a frame resource (§6.7) that the game's draw systems read. The `World`'s
  `Camera` stays the simulation's, so the replay and the hash do not change.
- The cursor needs nothing: the OS draws it **[fact]**. 6b's GPU queue length is the other half of hiding latency.

### 6.6 The inspector

`inspector_imgui` builds its ImGui frame (`NewFrame`, the widgets, the edits, `ImGui::Render`) in an `Extract` system,
where it may read and write the `World`, and only submits the draw data in `Overlay`, now a render phase. Its edits stay
direct, because they run at the synchronization point **[author decision]**. Its `Frontend` moves from a `World`
resource to a frame resource (§6.7). Its event filter keeps running on the main thread, where the events arrive.

### 6.7 Frame resources

Render systems need state that is neither the `World` nor a snapshot: the native host's `Surface` (the window and
`SDL_Renderer`), the inspector's `Frontend`, the CPU render buffer of §7, the late camera. Today the first two are
`World` resources (`run.cpp` reads `Surface` from the `World` every frame) **[fact]**.

**[user decision]** The engine holds a second resource store, *frame resources*, outside the `World` and owned by the
frame thread:

- A plugin, game or host inserts and finds them through the engine, like `World` resources.
- One parameter type gives a system `const` or mutable access to one, and it enters the declared-access conflict graph
  like a `World` resource.
- `Extract` and render systems may take them. A fixed-step system may not: registration refuses it with an `OLY_ASSERT`
  that names the system and the type. So the simulation thread never touches them, and no lock guards them.
- The native host inserts `Surface` as a frame resource and reads it from there each frame, without waiting for the
  simulation.
- They are not saved and not hashed, like services.

They are the render-side counterpart of the `World` resources, the same role Bevy's render world plays **[inference]**.
`AssetServer` stays an engine control the simulation updates; render access to it is 6b's question.

### 6.8 C API and TypeScript

The C API gets the `pipelined` option and the wait call of §6.4, and nothing else. The TS client and `web` stay sequential; the render-phase
restriction of §6.2 holds on them too, since it is checked at registration. `limits.md` records that `web` has no
pipeline.

## 7. The Enxame

- A game-level snapshot type (the entities' positions, kind and size; the visible blocked tiles), filled by an `Extract`
  system, replaces the `World` reads of `drawMap` and `drawEntities`. It stays a game type: 6b's `render2d` brings the
  engine-level one.
- **CPU render workload [author decision].** The headless harness has no window. For the overlap to mean something, it
  gets a render system that walks the snapshot and writes four vertices (position ± half size, color) per entity into a
  preallocated buffer, the CPU part of a real draw. This workload is new, so roadmap rule 7 freezes it here: its
  baseline is the pipeline-off run of the same commit, not phase 0.
- The window build runs pipelined with the late camera.

## 8. Gate

All measured as the roadmap requires (release build, median of 10, side by side with the phase 0 commit where a ratio
against phase 0 is named), in S1 at 100 000 enemies:

1. **Overlap.** The harness records per frame the interval of the fixed steps (simulation thread) and of the render
   phases (frame thread), from the per-system timings. In every frame after the first two, the render interval
   intersects the simulation interval. The frame time is the loop period, from one `frame` call to the next (the headless
   loop has no vsync), recorded with the pipeline on and off; its ratio becomes a target only after this first
   measurement (rule 4). The timings of the steps a frame launched are read after the next frame's join, so the
   measurement never makes the simulation wait early **[author decision]**.
2. **No regression.** S1's step is measured with the pipeline off, as the wall time of `frame` is today
   (`games/enxame/native/headless.cpp`), and stays within the ratio against phase 0 already in force; the extraction's
   time is recorded on its own **[author decision]**.
3. **Determinism.** S5's `World` hash is the same with the pipeline on and off, on 1 and N threads, and equal to `web`.
4. **Functional, by tests.** Registration refuses a `World` parameter in a render phase. An `Extract` system with
   `Changed<T>` sees the changes since the last extraction into the same buffer. The late camera equals, bit for bit,
   the camera the next frame extracts. A fixed-step system that takes a frame resource is refused. The inspector still
   edits a field. An exception on the simulation thread reaches the next `frame` call.

Results go to `docs/reference/benchmarks/` like phase 5's.

## 9. Risks

| Risk | Effect | Owner |
|---|---|---|
| Extraction cost at 100 000 entities | eats the overlap's gain | measured in gate 1; 6b makes it incremental where it matters |
| The frame thread is busy and the simulation idle, or the reverse | the pool's threads sit out while render runs alone | recorded in gate 1; parallel render is a later phase's question |
| A caller touches its `World` between frames without the wait | a data race the join cannot see | docs contract (§6.4); a debug check if cheap |
| Late camera and extracted camera disagree | the view jumps when the simulation catches up | one shared pure function (§6.5); a test checks equality |
| WSL2 noise on the overlap timing | a false fail | gate 1 is intersection, not a duration |

## 10. Left to the builder

- The exact names: the snapshot registration, the two snapshot parameters, the extract schedule kind and phase, the
  pipeline option, the late input view, the frame resource parameter, the wait call.
- How the per-buffer `lastRun` tick is passed to `Extract` systems.
- What `SystemTiming::thread` reports for the simulation thread.
- The Enxame snapshot's layout and the harness option that turns the pipeline on.
- The test cases, through the `add-test-case` skill.
