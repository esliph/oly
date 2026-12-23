# camera2d

[Reference](../../README.md#reference) · [Plugins](README.md)

A 2D camera that the player pans and zooms: a `Camera` resource, three actions that move it, and the system that applies them. The engine does not draw: the game reads `Camera` where it draws.

## Turn it on

`PLUGINS camera2d` in `oly_add_game` ([CMake](../cmake.md)).

```cmake
oly_add_game(<target>
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${gameSources}
  DEPENDS ecs app input native_host
  PLUGINS camera2d)
```

| | |
|---|---|
| CMake target | `oly::camera2d` |
| turns on | `essentials2d`, `math`, `shapes2d` |
| C++ namespace and headers | `oly::camera2d`, `oly/camera2d/plugin.hpp`, `oly/camera2d/schema.generated.hpp` |
| qualified names | `camera2d::<Name>` |
| TypeScript module | `camera2d.generated.ts` |
| environments | `native` and `web` |

## Resources

### `Camera`

```
resource Camera { x: f32, y: f32, zoom: f32 }
```

The centre of the view in world units and its zoom. Installing the plugin inserts `Camera{0, 0, 1}` when the `World` has no `Camera`; two engines on one `World` share one. A game reads it with `Res<const oly::camera2d::Camera>` and may write it with `Res<oly::camera2d::Camera>`. It is part of a save, as every `.oly` resource is ([Save and restore](../contract/save-and-restore.md)).

### `CameraBounds`

```
resource CameraBounds { minX: f32, minY: f32, maxX: f32, maxY: f32 }
```

The area, in world units, that the visible area stays inside. On an axis where the map is smaller than the view, the camera sits at the centre of the map. Installing the plugin inserts `oly::camera2d::Unbounded` (infinities) when the `World` has none; a side left infinite is open. It is part of a save.

The limit applies in `advanceCamera` and, at the end of each step, in the phase `Framing`, so what the game writes to `Camera` until `UpdateAfter` is limited in the same step. Finite bounds need a `Viewport`; inverted bounds or a missing `Viewport` stop with `OLY_ASSERT` ([Errors](../errors.md#camera2d)). `insideBounds(camera, bounds, viewport)`, in `oly/camera2d/bounds.hpp`, is the same rule as a pure function.

### `CameraTarget` and `CameraFollow`

```
tag CameraTarget
resource CameraFollow { velocity: math::Vector2, cutRequested: u32 }
```

The camera follows the entity with `CameraTarget` and `WorldTransform`; two such entities stop with `OLY_ASSERT` ([Errors](../errors.md#camera2d)). `frameCamera` moves `Camera` to the target with a damped spring, `followFrequency` and `followDamping` of `SimulationSettings`; a frequency of 0 holds the camera on the target. `CameraFollow` is inserted when the `World` has none and holds the velocity of the spring. It is part of a save.

- `requestCut(follow)` makes the next `frameCamera` with a target place the camera on it, with velocity 0. With no target the request waits for one.
- With a target, `pan` does nothing and zoom still works; the late camera stays on the extracted position.
- With no target the camera stops.
- An axis that `CameraBounds` stops loses its velocity.
- A system that reads `Camera` before `Framing` sees the camera of the step before.
- The follow reads `WorldTransform`, which does not see a `Position` changed after `Propagation`: to teleport with a cut, move the target up to `Update`, or call `essentials2d::propagateFrom`.
- With a target, `Camera` does not have the same bits on `native` and `web`.

### `CameraShake` and `FrameSettings`

```
resource CameraShake { trauma: f32 }
```

```cpp
struct FrameSettings { float shakeDistance = 12.0f; float shakeScale = 1.0f; };
```

A system shakes the camera by adding to `trauma`. In `Framing`, `decayShake` limits it to 0..1 and removes 1 per second. `CameraShake` is inserted when the `World` has none and is part of a save.

`FrameSettings` is a frame resource, from `Config::frame`: `shakeDistance` is the offset at trauma 1, in logical units, and `shakeScale` is the option of the player, 0 turning the shake off.

The shake is not in `Camera` nor in `LateCamera::camera`: `advanceLateCamera` writes `LateCamera::offset`, in world units, at most `trauma² · shakeDistance · shakeScale / zoom` on each axis, and the game adds it where it draws. It is smooth noise on the simulation clock, so it stands still while the game is paused. It may show up to `shakeDistance` outside `CameraBounds`. `shakeOffset(trauma, zoom, time, settings)`, in `oly/camera2d/shake.hpp`, is the same rule as a pure function.

### `Viewport`

```cpp
struct Viewport { float width = 0.0f; float height = 0.0f; };
```

The logical size of the window, in `oly/camera2d/view.hpp`. Installing the plugin inserts `Viewport{}` when the `World` has none; the game writes its size before it converts. It is not part of a save: a load keeps the size of the window that loads.

### `SimulationSettings`

| Field | Default | Meaning |
|---|---|---|
| `panSpeed` | 400 | world units per second at zoom 1 |
| `zoomRate` | 1.5 | zoom factor per second |
| `minimumZoom` | 0.05 | smallest zoom, above 0 |
| `maximumZoom` | 8 | largest zoom, not under `minimumZoom` |
| `followFrequency` | 2 | Hz of the spring that follows the target; 0 holds the camera on it |
| `followDamping` | 0.8 | damping of that spring, 0 to 1 |

A `World` resource, not part of a save. Installing the plugin inserts it from `Config::simulation` when the `World` has none; a change applies from the next step. The late camera reads the values of the extraction.

```cpp
engine.installPlugin<oly::camera2d::Plugin>(oly::camera2d::Config{.simulation = {.panSpeed = 100.0f}});
```

## Conversions

In `oly/camera2d/view.hpp`, pure functions of a `Camera` and a `Viewport`; a screen point has its origin in the top left corner.

| Function | Returns |
|---|---|
| `screenToWorld(camera, viewport, point)` | the world `math::Vector2` under the screen point |
| `worldToScreen(camera, viewport, point)` | the screen `math::Vector2` of the world point |
| `visibleArea(camera, viewport)` | the `shapes2d::Aabb` of the world on screen, which `ColliderIndex::overlapping` takes |

A `Viewport` with a side that is not above 0 stops with `OLY_ASSERT` ([Errors](../errors.md#camera2d)).

## Actions

```
action pan: axis2d
action zoomIn: button
action zoomOut: button
```

The plugin declares the actions and binds no button to them: the game binds them ([Input in C++](../cpp/input.md)).

```cpp
engine.actions().bind(oly::camera2d::pan, {oly::input::Key::W, oly::input::Key::S, oly::input::Key::A, oly::input::Key::D});
engine.actions().bind(oly::camera2d::zoomIn, oly::input::Key::E);
engine.actions().bind(oly::camera2d::zoomOut, oly::input::Key::Q);
```

## Systems

| Name | Runs in | What it does |
|---|---|---|
| `moveCamera` | `oly::app::Update` | moves and zooms `Camera` from the actions, every fixed step |
| `frameCamera` | `oly::camera2d::Framing`, a fixed-step phase after `oly::app::UpdateAfter` | follows the `CameraTarget` and keeps `Camera` inside `CameraBounds` |
| `decayShake` | `oly::camera2d::Framing` | limits `CameraShake::trauma` to 0..1 and removes 1 per second |

In each step, with `dt` the length of the step:

- `x` and `y` move by the `pan` axis times `panSpeed / zoom · dt`.
- While `zoomIn` is held, `zoom` is multiplied by `1 + zoomRate · dt`; while `zoomOut` is held, divided by it.
- `zoom` is then clamped to `[minimumZoom, maximumZoom]`; a range that does not start above 0, or ends under its start, stops with `OLY_ASSERT` ([Errors](../errors.md#camera2d)).

`moveCamera` reads the action map, `SimulationSettings`, `CameraBounds`, `Viewport` and the `WorldTransform` of the `CameraTarget`, and writes `Camera`. A game system of `Update` that reads or writes `Camera`, or that writes one of the others (a `ecs::World&` system included), needs an order against `moveCamera` ([Declared access and parallel systems](../contract/parallel.md)). A game that names a system `moveCamera` collides with it.

A phase of a game or a plugin that is only `.after<oly::app::UpdateAfter>()` has no order against `Framing` and stops the first frame: the game calls `engine.phase<ThatPhase>().after<oly::camera2d::Framing>()`, or `before`.

## The late camera

A render system cannot read `Camera`, a `World` resource. With the pipelined mode ([The pipelined mode](../cpp/engine-and-systems.md#the-pipelined-mode)) it also cannot wait for the steps of the frame, so the plugin publishes the camera the render phases draw with:

| Name | Runs in | What it does |
|---|---|---|
| `extractCamera` | `oly::app::Extract` | copies `Camera`, the trauma and the rules of `advanceCamera` into the snapshot `ExtractedCamera` |
| `advanceLateCamera` | `oly::camera2d::LateView`, a render phase before `oly::app::Render` | writes the frame resource `LateCamera`: the extracted camera advanced by the fixed steps the frame launched, with the action state those steps read (`LateActions`), unless the game is paused |

```cpp
void draw(oly::app::FrameRes<const oly::camera2d::LateCamera> late, /* ... */);
```

`moveCamera` and the late camera call one function, `advanceCamera(camera, input, rules, deltaTime)`, with the same input, so, with no `CameraTarget`, `LateCamera::camera` equals the `Camera` that the next extraction reads, bit for bit, and the view does not jump. With a target it stays on the extracted position, the step the sprites are drawn at. With the pipeline off no step is launched after the extraction: `LateCamera` equals the extracted `Camera`. `Camera` in the `World` stays the simulation's, so a replay and a hash do not change. A pause that a system requests inside the launched steps shows one frame late.

## In TypeScript

The game imports `camera2d.generated.js` to bind the actions, and passes its namespace to `loadRuntime` or `GameOptions.namespaces`:

```ts
import camera2d, { pan, zoomIn, zoomOut } from "../schema/camera2d.generated.js";

engine.actions.bind(pan, { up: "KeyW", down: "KeyS", left: "KeyA", right: "KeyD" });
engine.actions.bind(zoomIn, "KeyE");
engine.actions.bind(zoomOut, "KeyQ");
```

TypeScript has no call that reads a resource: a C++ system reads `Camera` ([Schema in TypeScript](../typescript/schema.md#resourcetype)).

A TypeScript system conflicts with every system of its phase, so with `camera2d` on it names the plugin's system: `"extractCamera"` in `Phase.Extract` and `"moveCamera"` in `Phase.Update` ([`before` and `after`](../typescript/engine-and-systems.md#systemregistrationbefore-and-systemregistrationafter)). With no order, the first `frame` stops. The draw system below shows only the ordering and draws in world coordinates. Applying the camera takes C++, since TypeScript cannot read a resource: a C++ system that draws, or one that copies the camera into a component of the game that `draw` queries.

```ts
engine
  .addSystem(Phase.Extract, "draw", (context) => {
    drawer.clear();
    context.query({ read: [Position], with: [Player] }).eachBlock((block) => {
      const position = block.read(Position);

      for (let row = 0; row < block.count; ++row) {
        drawer.square(position.x.get(row), position.y.get(row), PlayerSize);
      }
    });
  })
  .after("extractCamera");
```

A TypeScript system added to `Phase.Extract` after `draw` runs after it, so it needs no order against `extractCamera`.
