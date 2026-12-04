# essentials3d

[Reference](../../README.md#reference) · [Plugins](README.md)

Places entities in 3D and nests them: local `Position`, `Rotation` and `Scale`, a `Parent` link, and a derived `WorldTransform`. Why `WorldTransform` is derived: [Transforms](../../explanation/transforms.md). The 2D form is [essentials2d](essentials2d.md).

## Turn it on

`DIMENSION 3d` in `oly_add_game` turns it on, and the generated `setUpGame` installs it before the plugins of `PLUGINS` ([CMake](../cmake.md)).

```cmake
oly_add_game(<target>
  ENVIRONMENT native
  DIMENSION 3d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${gameSources}
  DEPENDS ecs app input native_host)
```

| | |
|---|---|
| CMake target | `oly::essentials3d` |
| C++ namespace and header | `oly::essentials3d`, `oly/essentials3d/schema.generated.hpp` |
| qualified names | `essentials3d::<Name>` |
| TypeScript module | `essentials3d.generated.ts` |
| environments | `native` and `web` |

Listing `essentials3d` in `PLUGINS` stops configure with `<target>: essentials3d comes from DIMENSION; do not list it in PLUGINS`. A game's `.oly` may declare a type with the same name as one of these: it is `game::<Name>`, another type.

## Components

These are the declarations of `plugins/essentials3d/essentials3d.oly`.

### `Position`

```
component Position { x: f32, y: f32, z: f32 }
```

The local position: relative to the parent's `WorldTransform`, or to the world for an entity with no `Parent`. Adding `Position` also adds `WorldTransform`.

### `Rotation`

```
component Rotation { x: f32, y: f32, z: f32, w: f32 }
```

The local rotation, a unit quaternion: `x`, `y` and `z` are its vector part and `w` its scalar part. An entity with no `Rotation` has the identity, `{ x: 0, y: 0, z: 0, w: 1 }`. The plugin does not normalize it.

### `Scale`

```
component Scale { x: f32, y: f32, z: f32 }
```

The local scale. An entity with no `Scale` has the scale 1 on the three axes.

### `Parent`

```
component Parent { entity: entity }
```

The entity this one nests under. Add it to nest an entity, add it again with another entity to move it, and remove it to make the entity a root again; the local values stay as they were. Change it with `add` or `remove`, never by writing `Parent::entity` through `get` or a query.

A `Parent` that names a dead entity, the entity itself or one of its descendants stops with `OLY_ASSERT`:

| Message | When |
|---|---|
| `add e=<entity> type=oly::essentials3d::Parent: parent e=<parent> is dead` | the parent is dead, including destroyed in the same flush |
| `add e=<entity> type=oly::essentials3d::Parent: an entity cannot be its own parent` | the entity names itself |
| `add e=<entity> type=oly::essentials3d::Parent: parent e=<parent> is a descendant of the entity` | the link would make a cycle |

Destroying an entity destroys its descendants, whichever way the destroy happens (direct, deferred, or by a scope). The children of one parent are destroyed in ascending entity index.

```cpp
const oly::ecs::Entity ship = context.spawn(oly::essentials3d::Position{100.0f, 50.0f, 0.0f});
const oly::ecs::Entity turret = context.spawn(oly::essentials3d::Position{10.0f, 0.0f, 0.0f}, oly::essentials3d::Parent{ship});
```

### `WorldTransform`

```
component WorldTransform { x: f32, y: f32, z: f32, rotationX: f32, rotationY: f32, rotationZ: f32, rotationW: f32, scaleX: f32, scaleY: f32, scaleZ: f32 }
```

The position, rotation and scale in the world; `rotationX` to `rotationW` are a quaternion in the order of `Rotation`. The plugin writes it; a game reads it and does not write it. A root's `WorldTransform` is its local values. A child's composes its parent's `WorldTransform` (`p`, with rotation `q`) with its local values, translate, then rotate, then scale, with no shear:

| Field | Value |
|---|---|
| `x`, `y`, `z` | `p` plus the vector `(p.scaleX · Position.x, p.scaleY · Position.y, p.scaleZ · Position.z)` rotated by `q` |
| `rotationX` to `rotationW` | the Hamilton product `q · Rotation`: the local rotation, then the parent's |
| `scaleX`, `scaleY`, `scaleZ` | `p.scaleX · Scale.x`, `p.scaleY · Scale.y`, `p.scaleZ · Scale.z` |

A parent with no `WorldTransform` counts as the identity. An entity with a `WorldTransform` and no `Position` keeps the value it has.

`WorldTransform` is up to date:

- once per fixed step, in the `Propagation` phase, for every entity with a `Position`;
- at once, when the component is added or the entity gains a `Parent`.

A change of a local value after `Propagation` reaches `WorldTransform` in the next step.

### `HasChildren`

```
tag HasChildren
```

The tag of an entity that has at least one child. The plugin adds and removes it; a game does not.

## Phases

### `oly::essentials3d::Propagation`

A phase of the fixed step, after `oly::app::Update` and before `oly::app::UpdateAfter`. It holds the system that writes `WorldTransform`. A game orders its own phases against it by this type ([Engine, loop and systems in C++](../cpp/engine-and-systems.md)).

## Systems and observers

| Name | Runs in | What it does |
|---|---|---|
| `propagateTransforms` | `Propagation` | writes the `WorldTransform` of every entity, each parent before its children |
| `rebuildHierarchy` | `RebuildDerived` | rebuilds the index of children from the `Parent` components, on the first frame |

The plugin also registers observers on the `World`: on add and on remove of `Parent`, on add of `WorldTransform` and on remove of `HasChildren`. A game that names a system `propagateTransforms` or `rebuildHierarchy` collides with these ([Engine, loop and systems in C++](../cpp/engine-and-systems.md)).

After a restore, `rebuildHierarchy` rebuilds the children index on the first frame, before the fixed steps of that frame.

## Limits

- `Position` implies `WorldTransform` on the `World` for the life of the `World`. After the `Engine` is destroyed, the observers are gone but the implication stays: a `Position` added later still brings a `WorldTransform` that nothing updates.
- The plugin installs once per `World`. Installing it on a `World` that had it installed, by a live `Engine` or a destroyed one, stops with `OLY_ASSERT` (`install type=oly::essentials3d::Plugin: the World already had it installed; essentials installs once per World`).

## In TypeScript

The game imports `essentials3d.generated.js` and passes its namespace to `loadRuntime` or `GameOptions.namespaces`. The keys of `spawn` values are qualified names:

```ts
import essentials3d, { Position } from "../schema/essentials3d.generated.js";

engine.world.spawn([Player, Position], { "essentials3d::Position": { x: 320, y: 180, z: 0 } });
```

The plugin's systems are C++: `createEngine` installs them ([Engine, loop and systems in TypeScript](../typescript/engine-and-systems.md#runtimecreateengine)).
