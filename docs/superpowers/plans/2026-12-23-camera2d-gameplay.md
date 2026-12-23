# `camera2d` for gameplay: Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:subagent-driven-development or superpowers:executing-plans, task by task. Load `code-style` and `add-test-case` before the first line of code.

**Goal:** `camera2d` gains conversions, the visible area, limits, a follow with a cut, a shake and settings.

**Architecture:** pure functions in new headers; `advanceCamera` takes the rules of the camera, so the simulation and the late camera share them; a new fixed-step phase `Framing`, after `UpdateAfter`, follows, limits and decays the shake.

**Tech Stack:** C++23, CMake, doctest, `./spur` (Docker).

**Spec:** `docs/superpowers/specs/2026-12-23-camera2d-gameplay-design.md`

## Global constraints

- Work on the branch `feat/camera2d-gameplay`. No push. No frozen hash of `games/enxame` changes.
- Commits, comments and docs in English. No dead zone, no `zoomAt`, no shake in `Camera`.
- Each task updates, with its own API: `docs/reference/plugins/camera2d.md`, the plugin table of `docs/reference/errors.md` for a new assert, and `## Unreleased` of `CHANGELOG.md`.
- A new suite and a death case enter `plugins/camera2d/native/tests/CMakeLists.txt`. `contract_death.cpp` follows the one of `plugins/math/native/tests/`. No `TEST_CASE` depends on an assert.
- A pipelined test sits inside `#if !defined(__EMSCRIPTEN__)`, as in `camera.cpp`.
- **"Check camera"** means `./spur check camera2d`, `PRESET=release ./spur check camera2d` and `PRESET=wasm-debug ./spur check camera2d`.
- **"Check enxame"** means `./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'`; every `enxame.hash.*`, `enxame.save.*` and `enxame.phase_order` passes with the hashes unchanged.
- **"Check docs"** means `git add -N` on new pages, then `./spur dev python3 -I tools/check_links.py --root .` and `./spur format-check`.

## Review focus

1. A load while the window has another logical size: the aim uses the current `Viewport` (Task 1).
2. A map smaller than the view, or smaller only after zooming out: centred, no oscillation (Task 3).
3. The target is destroyed while the camera moves: it stops, and the next target starts with velocity 0 (Task 4).
4. A cut requested in the step that spawns the target: the camera is on the target at the end of that step (Task 4).
5. Trauma far above 1, or a pause during a shake: the offset stays within `shakeDistance` and stands still (Task 5).

## Files

| File in `plugins/camera2d/` | Holds |
|---|---|
| `camera2d.oly` | the tag and the three resources |
| `native/include/oly/camera2d/view.hpp` | `Viewport`, the conversions, `visibleArea` (inline) |
| `native/include/oly/camera2d/plugin.hpp` | settings, `CameraRules`, `advanceCamera`, phases, snapshot, late camera, `Plugin` |
| `native/include/oly/camera2d/bounds.hpp` | `Unbounded`, `insideBounds` (inline) |
| `native/include/oly/camera2d/shake.hpp` | `shakeOffset` (inline) |
| `native/src/plugin.cpp` | the systems and `install` |
| `native/tests/{view,settings,bounds,follow,shake,contract_death}.cpp` | one suite each |

---

### Task 1: `Viewport` and conversions

**Files:** create `view.hpp`, `tests/view.cpp`, `tests/contract_death.cpp`; modify `native/CMakeLists.txt` (add `PLUGINS essentials2d math shapes2d`), `src/plugin.cpp`, `games/enxame/native/{combat.cpp,systems.hpp,scenario.cpp}`, the `camera2d` row of `docs/explanation/architecture/modules-and-boundaries.md`.

**Produces**, in `oly::camera2d`:

```cpp
struct Viewport { float width = 0.0f; float height = 0.0f; };
math::Vector2 screenToWorld(const Camera& camera, const Viewport& viewport, const math::Vector2& point);
math::Vector2 worldToScreen(const Camera& camera, const Viewport& viewport, const math::Vector2& point);
shapes2d::Aabb visibleArea(const Camera& camera, const Viewport& viewport);
```

- [ ] **Step 1: write `tests/view.cpp`**, with `Camera{100, 50, 2}` and `Viewport{640, 360}`:
  - "the centre of the screen is the centre of the camera": `screenToWorld({320, 180})` is exactly `{100, 50}`.
  - "a corner of the screen is a corner of the visible area": `screenToWorld({0, 0})` is `{-60, -40}`; `visibleArea` is `{-60, -40, 260, 140}`.
  - "worldToScreen undoes screenToWorld": for `{0, 0}`, `{13, 359}`, `{640, 360}`, `Approx` with epsilon 0.001.
  - "a load keeps the current Viewport": save with `Viewport{640, 360}`, restore in an `Engine` with `Viewport{1280, 720}`; it is still `1280, 720`.
- [ ] **Step 2: death case `viewport_not_set`**: `screenToWorld` with `Viewport{}`; required substrings `screenToWorld`, `Viewport`.
- [ ] **Step 3: run `./spur check camera2d`**; it fails to build, `view.hpp` missing.
- [ ] **Step 4: implement.** Keep the shape `camera.x + (point.x - viewport.width / 2.0f) / camera.zoom`: it is the formula of `placeTurret`, and the S5 hash depends on its bits. `install` inserts `Viewport{}` when the World has none.
- [ ] **Step 5: `placeTurret`** takes `Res<const Viewport>` and calls `screenToWorld`; `configureScenario` writes `Viewport{LogicalWidth, LogicalHeight}` before its `switch`.
- [ ] **Step 6: check camera, check enxame, docs, check docs.** Commit `feat(camera2d): convert between screen and world`.

### Task 2: settings

**Files:** modify `plugin.hpp`, `src/plugin.cpp`; create `tests/settings.cpp`.

**Consumes:** `Viewport`. **Produces:**

```cpp
struct SimulationSettings { float panSpeed = 400.0f; float zoomRate = 1.5f; float minimumZoom = 0.05f; float maximumZoom = 8.0f; };
struct Config { SimulationSettings simulation = {}; };
struct CameraRules { SimulationSettings settings; };
Camera advanceCamera(Camera camera, CameraInput input, const CameraRules& rules, float deltaTime);
struct ExtractedCamera { Camera camera{}; CameraRules rules{}; };
```

`Plugin` gets `using Config = camera2d::Config;` and `explicit Plugin(Config config = {})`, as `tuning::Plugin` does. Tasks 3 to 5 add fields to these structs.

- [ ] **Step 1: write `tests/settings.cpp`:**
  - "Config sets the pan speed": `panSpeed = 100`, zoom 1, pan right for 60 steps: `x` is `Approx(100)`.
  - "a change of the settings applies from the next step": 60 steps at 400, then `panSpeed = 0` and 60 more: `x` is `Approx(400)`.
  - "the zoom range comes from the settings": `minimumZoom = 0.5`, `maximumZoom = 2`, 600 steps each way: 2, then 0.5.
  - "the late camera uses the settings of the World" (pipelined): `panSpeed = 100`, the comparison of `runWithInput` in `camera.cpp`, bit for bit.
- [ ] **Step 2: death case `zoom_range_invalid`**: `minimumZoom = 0`; substrings `SimulationSettings`, `minimumZoom`. The assert is in `advanceCamera` and also refuses `maximumZoom < minimumZoom`.
- [ ] **Step 3: run, fail, implement.** The four constants of `plugin.cpp` go away; `extractCamera` copies the settings into `rules`.
- [ ] **Step 4: check camera, docs, check docs.** The new argument of `advanceCamera` goes under `### Breaking`. Commit `feat(camera2d)!: take the pan and zoom from settings`.

### Task 3: limits and the phase `Framing`

**Files:** modify `camera2d.oly`, `plugin.hpp`, `src/plugin.cpp`, `games/enxame/desktop/window_game.cpp`, `games/enxame/native/scenario.cpp`, `games/enxame/tests/check_phase_order.cmake`, `docs/how-to/write-a-plugin.md`; create `bounds.hpp`, `tests/bounds.cpp`.

**Produces:** the resource `CameraBounds` of the spec, `struct Framing {}`, and:

```cpp
inline constexpr CameraBounds Unbounded; // minus infinity to infinity on both axes
Camera insideBounds(Camera camera, const CameraBounds& bounds, const Viewport& viewport);
struct CameraRules { SimulationSettings settings; CameraBounds bounds = Unbounded; Viewport viewport; };
```

- [ ] **Step 1: write `tests/bounds.cpp`**, with `Viewport{640, 360}` and bounds `{0, 0, 1000, 1000}` unless said:
  - "the visible area stays inside": `insideBounds(Camera{0, 0, 1})` is `{320, 180, 1}`; `{2000, 2000, 1}` gives `{680, 820, 1}`.
  - "a map smaller than the view is centred": zoom 0.5 gives `x == 500`; `y` still clamps to at most 640.
  - "applying the limit twice gives the same bits": 200 cameras from a `math::Random`, `memcmp`.
  - "with no limit the camera keeps its bits, and needs no Viewport": `Unbounded`, `Viewport{}`.
  - "one open side": `{0, 0, infinity, infinity}` clamps only the low side.
  - "a camera the game writes in UpdateAfter is limited in the same step".
  - "the late camera equals the next extraction with a limit active, bit for bit" (pipelined): `D` and `Q` held, at 60 Hz and at 144 Hz, 100 frames each. Require that the limit was reached.
- [ ] **Step 2: death cases** `bounds_inverted` (`minX > maxX`; substrings `CameraBounds`, `minX`) and `bounds_without_viewport` (finite bounds, `Viewport{}`; substrings `CameraBounds`, `Viewport`).
- [ ] **Step 3: run, fail, implement.** `advanceCamera` ends with `insideBounds`. `engine.addPhase<Framing>(app::FixedStep{}).after<app::UpdateAfter>()`, with the system `frameCamera`, which calls `insideBounds`. `moveCamera` and `extractCamera` read the bounds and the `Viewport`.
- [ ] **Step 4: Enxame.** `WindowSync` becomes `.after<oly::camera2d::Framing>()`; `expectedPhases` gains `oly::camera2d::Framing` after `oly::app::UpdateAfter`; `configurePlayableGame` sets the bounds to `0, 0` and the map size times the tile size. No other scenario gets bounds, so no measured run changes.
- [ ] **Step 5: check camera, check enxame, docs, check docs.** `### Breaking`: a phase that is only `.after<UpdateAfter>()` adds an order against `camera2d::Framing`; a game lists one more flush entry. `write-a-plugin.md` says today that `.after<UpdateAfter>()` is ordered against every phase: that stops being true with `camera2d` on, so it shows the game ordering the plugin's phase with `engine.phase<lifetime::Expiry>().after<oly::camera2d::Framing>()`. Commit `feat(camera2d)!: keep the camera inside the map`.

### Task 4: follow and cut

**Files:** modify `camera2d.oly`, `plugin.hpp`, `src/plugin.cpp`, `docs/how-to/gameplay/camera-that-follows.md`; create `tests/follow.cpp`.

**Produces:** the tag `CameraTarget`, the resource `CameraFollow`, `void requestCut(CameraFollow& follow)`, `followFrequency = 2` and `followDamping = 0.8` in `SimulationSettings`, `bool following = false` in `CameraRules`. Every reader finds the target with `Query<const essentials2d::WorldTransform, ecs::With<CameraTarget>>::trySingle`.

- [ ] **Step 1: write `tests/follow.cpp`**, with `essentials2d` installed and a target at `{300, 200}`:
  - "the camera reaches the target": 600 steps, `Approx` epsilon 0.001.
  - "a frequency of 0 holds the camera on the target": one step, exactly `{300, 200}`.
  - "a target that is a child is followed in the world": parent at `{100, 0}`, child at `{10, 0}`, frequency 0, `x == 110`.
  - "a cut places the camera and clears the velocity": one step after `requestCut`: exactly the target, velocity 0, `cutRequested == 0`.
  - "a cut with no target waits for one": request, 5 steps, spawn the target, one step: on it.
  - "a cut in the step that spawns the target": an `Update` system spawns it through `Commands` and requests the cut; on it at the end of that step.
  - "with no target the camera stops": destroy the target while moving; the position does not change in the next 10 steps and the velocity is 0.
  - "pan does nothing with a target, zoom does".
  - "with a target the late camera stays on the extracted position" (pipelined, 144 Hz, `D` held, 100 frames): `late.x` and `late.y` equal those of the extraction of the same frame, bit for bit.
  - "the limit holds the followed camera": bounds `{0, 0, 1000, 1000}`, target at `{0, 0}`: ends at `{320, 180}`, with velocity 0.
- [ ] **Step 2: death case `two_targets`**; substrings `trySingle`, `WorldTransform`.
- [ ] **Step 3: run, fail, implement.** `frameCamera` follows, then limits, then clears the velocity of each axis the limit changed. `advanceCamera` skips the pan when `rules.following`.
- [ ] **Step 4: docs.** The reference states: a reader before `Framing` sees the camera of the step before; a teleport with a cut happens up to `Update` or calls `propagateFrom`; the bits differ between `native` and `web` with a target. The recipe uses `CameraTarget`, `SimulationSettings` and `requestCut` in place of its two systems, and its own `CameraFollow` goes away; its TypeScript section keeps working.
- [ ] **Step 5: check camera, check enxame, check docs.** Commit `feat(camera2d): follow a target`.

### Task 5: shake

**Files:** modify `camera2d.oly`, `plugin.hpp`, `src/plugin.cpp`, `games/enxame/desktop/window_game.cpp`; create `shake.hpp`, `tests/shake.cpp`.

**Produces:** the resource `CameraShake`, and:

```cpp
struct FrameSettings { float shakeDistance = 12.0f; float shakeScale = 1.0f; };
struct Config { SimulationSettings simulation = {}; FrameSettings frame = {}; };
math::Vector2 shakeOffset(float trauma, float zoom, double time, const FrameSettings& settings);
struct LateCamera { Camera camera{}; math::Vector2 offset{}; };
```

`ExtractedCamera` gains `float trauma = 0.0f`.

- [ ] **Step 1: write `tests/shake.cpp`:**
  - "no trauma or a scale of 0 gives an offset of exactly 0".
  - "the offset stays within the distance": trauma 50, zoom 2, 1000 times 7 ms apart: `|x|` and `|y|` at most 6, and at least one above 1.
  - "the offset is continuous": trauma 1, zoom 1, times 1 ms apart over 2 s: no change above 1 unit.
  - "trauma decays by 1 per second": from 1, 30 steps leave `Approx(0.5)`, 120 steps leave exactly 0; from 50, one step leaves at most 1.
  - "Camera is the same with and without trauma": 100 steps with pan and zoom, `memcmp`.
  - "a pause freezes the offset": trauma 1, pause, then frames 5 ms apart: every offset after the first paused frame has the same bits and is not 0.
- [ ] **Step 2: run, fail, implement.** Noise, per axis (0 for x, 1 for y), so that both sides of a cell edge agree:

  ```cpp
  const double position = time * ShakeFrequency; // 15 per second
  const double cell = std::floor(position);
  const uint64_t key = static_cast<uint64_t>(cell) * 2 + axis;
  const float amount = math::smoothstep(0.0f, 1.0f, static_cast<float>(position - cell));

  return math::mix(math::hashUnit(key), math::hashUnit(key + 2), amount) * 2.0f - 1.0f;
  ```

  `advanceLateCamera` passes `step.time` when paused, and `step.time + step.interpolation * step.fixedDeltaTime` otherwise. `decayShake` runs in `Framing`.
- [ ] **Step 3: Enxame.** `copyLateCamera` adds `late->offset` to the centre.
- [ ] **Step 4: check camera, check enxame, docs.** The reference says who adds the offset, that `Camera` never has it, and that `shakeScale` is the player's option. Commit `feat(camera2d): shake the late camera`.

### Task 6: close

- [ ] **Step 1: shared docs.** Update the `camera2d` text of `docs/explanation/architecture/plugins.md`, `docs/reference/plugins/README.md` and `docs/reference/glossary.md` (viewport, camera bounds, camera target, trauma). Check docs.
- [ ] **Step 2: reviews.** Run `concurrency-reviewer` on the branch and fix what it confirms; run `./spur tsan-test`.
- [ ] **Step 3: full run.** `./spur test`, `./spur consumer-native`, check enxame.
- [ ] **Step 4: look at it.** The user runs the Enxame window: the camera stops at the edge of the map, the turret lands under the cursor at every zoom.
- [ ] **Step 5: commit** `docs(camera2d): describe the camera for gameplay`.
