# The `camera2d` plugin for gameplay: design

Date: 2026-12-23. Written on `develop` at `873fe07`. It is the `camera2d` half of stage 4 of
`2026-12-22-game-mechanics-roadmap-design.md`. Input: a study of 2026-12-23 kept outside the repository; what matters of it
is here.

Marking: **[user decision]** was approved in the conversation; **[author decision]** was my choice while writing, which the
user may review; **[fact]** was read in the code; **[study]** was measured by the study, not repeated here.

## 1. Intent

A game stops rewriting the camera: aim with the mouse, know what is on screen, stay inside the map, follow a target, shake
on impact. The pieces work in the pipelined mode, where a camera rule written by a game fails with no message.

## 2. Goals, non-goals, anti-goals

Goals: conversions and the visible area; limits; follow with a cut; shake; settings. `games/enxame` uses the conversions, the
limits and the shake offset.

Non-goals **[user decision]**:

- A dead zone: no game uses one.
- Zoom on the cursor (`zoomAt`): the engine has no mouse wheel input **[fact]**.
- Interpolation, rotation, split screen, pixel snapping, rails, several targets.
- The port of an experiment that closes stage 4. It comes after, in its own change; `pulsar` has its own shake.

Anti-goals: shake inside `Camera`; a simulation system that reads the window; a change to a frozen hash of `games/enxame`.

## 3. Approaches

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| 1 | the plugin runs the rules (limits, follow, shake) | one more phase in every game with `camera2d` | **chosen [user decision]** |
| 2 | pure functions only, the game registers the systems | no new phase; `advanceLateCamera` does not repeat a rule of the game, so with the pipeline on the late camera leaves the limit by up to 6.67 units and oscillates at 144 Hz **[study]** | rejected |

Limits, follow and shake are separate resources, not fields of `Camera`: `Camera{x, y, zoom}` keeps compiling
**[user decision]**.

## 4. Design

### 4.1 Types

In `camera2d.oly`, so in the save:

```
tag CameraTarget
resource CameraBounds { minX: f32, minY: f32, maxX: f32, maxY: f32 }
resource CameraFollow { velocity: math::Vector2, cutRequested: u32 }
resource CameraShake { trauma: f32 }
```

In C++, out of the save:

| Type | Side | Fields and defaults |
|---|---|---|
| `Viewport` | World | `width = 0`, `height = 0`, in logical units |
| `SimulationSettings` | World | `panSpeed = 400`, `zoomRate = 1.5`, `minimumZoom = 0.05`, `maximumZoom = 8`, `followFrequency = 2`, `followDamping = 0.8` |
| `FrameSettings` | frame | `shakeDistance = 12` (logical units at trauma 1), `shakeScale = 1` (the player's option; 0 turns the shake off) |
| `Config` | install | `simulation`, `frame` |

- `Viewport` is not in the `.oly`: a load would bring back the size of the window that saved, and the aim would miss
  **[user decision]**. The game fills it with its logical size.
- Two settings, one per side, because a frame-side menu cannot write the `World` **[fact; user decision]**. The test plugin
  `tuning` has the same split.
- `install` inserts each World resource only when the `World` has none, as it does with `Camera` today. `CameraBounds` starts
  as `Unbounded` (infinities).
- The numbers of `FrameSettings` and of the follow are starting values, not measured.

### 4.2 Conversions

`screenToWorld`, `worldToScreen` and `visibleArea` are pure functions of a `Camera` and a `Viewport`; points are
`math::Vector2`, the area is `shapes2d::Aabb`, which `ColliderIndex::overlapping` takes. A `Viewport` that is not above 0
stops with `OLY_ASSERT`.

### 4.3 Limits

The visible area stays inside `CameraBounds`; on an axis where the map is smaller than the view, the camera sits at the
centre of the map. The limit applies:

1. in `advanceCamera`, which the simulation and the late camera share;
2. at the end of the step, in the new phase, after the follow and after what the game wrote in `UpdateAfter`
   **[user decision]**.

Applying it twice gives the same bits as once, so the late camera still equals the next extraction. Finite limits need a
`Viewport`; infinite ones do not.

### 4.4 The phase `Framing` and the follow

`Framing` is a fixed-step phase after `UpdateAfter`, so no system of a game that reads `Camera` in `UpdateAfter` (such as
`fireRailgun`) needs a new order. Its system `frameCamera` follows, then limits.

- The target is the entity with `CameraTarget` and `WorldTransform`; two stop with `OLY_ASSERT`.
- The follow is `math::springStep` with the two settings. `followFrequency = 0` holds the camera on the target
  **[author decision: the recipe has this version today]**.
- An axis that the limit stops has velocity 0, so the camera leaves the edge with no delay **[author decision]**.
- With a target, `pan` does nothing and zoom still works, in the simulation and in the late camera. The late camera then
  stays on the extracted position, the same step the sprites are drawn at.
- `requestCut(CameraFollow&)` makes the next `Framing` place the camera on the target with velocity 0. With no target the
  request waits for one **[author decision]**.
- A cut reads `WorldTransform`, which does not see a `Position` changed after `Propagation`. A game teleports up to `Update`,
  or calls `essentials2d::propagateFrom` **[fact]**.
- A system that reads `Camera` before `Framing` sees the camera of the step before.

**Cost of the phase [fact, found while writing].** Two phases of one schedule with no order between them stop the first
frame. A game or a plugin whose own phase is only `.after<UpdateAfter>()` now adds an order against `Framing`; `WindowSync` of
`games/enxame` is one. A plugin that does not know `camera2d` needs no change: the game orders its phase with
`engine.phase<ThatPhase>().after<camera2d::Framing>()`. The change goes under `### Breaking`.

### 4.5 Shake

- A system adds to `CameraShake::trauma`. `decayShake`, in `Framing`, limits it to 0..1 and removes 1 per second.
- `LateView` writes `LateCamera::offset`, in world units: per axis, smooth noise in -1..1 times
  `trauma² · shakeDistance · shakeScale / zoom`. The game adds it where it draws. `LateCamera::camera` has no shake.
- The noise interpolates `math::hashUnit` 15 times per second of the simulation clock plus `interpolation`, so it has no
  state and is smooth at any refresh rate. Paused, it reads the clock alone and stands still.
- The offset may show up to `shakeDistance` outside the limits.

### 4.6 Same bits

The spring uses `exp`, `sin` and `cos`, so with a target `Camera` differs between `native` and `web`. Without one, nothing
changes.

## 5. Left to the builder

The split of the files, the names inside anonymous namespaces, the text of the asserts beyond what the plan fixes.
