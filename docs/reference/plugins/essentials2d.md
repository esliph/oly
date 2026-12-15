# essentials2d

[Reference](../../README.md#reference) · [Plugins](README.md)

Places entities in 2D and nests them: local `Position`, `Rotation` and `Scale`, a `Parent` link, and a derived `WorldTransform`. Why `WorldTransform` is derived: [Transforms](../../explanation/transforms.md). The 3D form is [essentials3d](essentials3d.md).

## Turn it on

`DIMENSION 2d` in `oly_add_game` turns it on, and the generated `setUpGame` installs it before the plugins of `PLUGINS` ([CMake](../cmake.md)). A plugin that depends on it, such as [physics2d](physics2d.md), turns it on too.

```cmake
oly_add_game(<target>
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${gameSources}
  DEPENDS ecs app input native_host)
```

| | |
|---|---|
| CMake target | `oly::essentials2d` |
| C++ namespace and header | `oly::essentials2d`, `oly/essentials2d/schema.generated.hpp` |
| qualified names | `essentials2d::<Name>` |
| TypeScript module | `essentials2d.generated.ts` |
| environments | `native` and `web` |

Listing `essentials2d` in `PLUGINS` stops configure with `<target>: essentials2d comes from DIMENSION; do not list it in PLUGINS`. A game's `.oly` may declare a type with the same name as one of these: it is `game::<Name>`, another type.

## Components

These are the declarations of `plugins/essentials2d/essentials2d.oly`.

### `Position`

```
component Position { x: f32, y: f32 }
```

The local position: relative to the parent's `WorldTransform`, or to the world for an entity with no `Parent`. Adding `Position` also adds `WorldTransform`.

### `Rotation`

```
component Rotation { angle: f32 }
```

The local rotation, in radians. An entity with no `Rotation` has the angle 0.

### `Scale`

```
component Scale { x: f32, y: f32 }
```

The local scale. An entity with no `Scale` has the scale 1 on both axes.

### `Parent`

```
component Parent { entity: entity }
```

The entity this one nests under. Add it to nest an entity, add it again with another entity to move it, and remove it to make the entity a root again; the local values stay as they were. Change it with `add` or `remove`, never by writing `Parent::entity` through `get` or a query.

A `Parent` that names a dead entity, the entity itself or one of its descendants stops with `OLY_ASSERT`:

| Message | When |
|---|---|
| `add e=<entity> type=oly::essentials2d::Parent: parent e=<parent> is dead` | the parent is dead, including destroyed in the same flush |
| `add e=<entity> type=oly::essentials2d::Parent: an entity cannot be its own parent` | the entity names itself |
| `add e=<entity> type=oly::essentials2d::Parent: parent e=<parent> is a descendant of the entity` | the link would make a cycle |

Destroying an entity destroys its descendants, whichever way the destroy happens (direct, deferred, or by a scope). The children of one parent are destroyed in ascending entity index.

```cpp
const oly::ecs::Entity ship = context.spawn(oly::essentials2d::Position{100.0f, 50.0f});
const oly::ecs::Entity turret = context.spawn(oly::essentials2d::Position{10.0f, 0.0f}, oly::essentials2d::Parent{ship});
```

### `WorldTransform`

```
component WorldTransform { x: f32, y: f32, angle: f32, scaleX: f32, scaleY: f32 }
```

The position, angle and scale in the world. The plugin writes it; a game reads it and does not write it. A root's `WorldTransform` is its local values. A child's composes its parent's `WorldTransform` (`p`) with its local values, translate, then rotate, then scale, with no shear:

| Field | Value |
|---|---|
| `x` | `p.x + cos(p.angle) · p.scaleX · Position.x − sin(p.angle) · p.scaleY · Position.y` |
| `y` | `p.y + sin(p.angle) · p.scaleX · Position.x + cos(p.angle) · p.scaleY · Position.y` |
| `angle` | `p.angle + Rotation.angle` |
| `scaleX`, `scaleY` | `p.scaleX · Scale.x`, `p.scaleY · Scale.y` |

A parent with no `WorldTransform` counts as the identity. An entity with a `WorldTransform` and no `Position` keeps the value it has.

`WorldTransform` is up to date:

- once per fixed step, in the `Propagation` phase, for every entity with a `Position`;
- at once, when the component is added or the entity gains a `Parent`.
- at once, for the roots given to `propagateFrom` and their descendants.

A change of a local value after `Propagation` reaches `WorldTransform` in the next step.

### `HasChildren`

```
tag HasChildren
```

The tag of an entity that has at least one child. The plugin adds and removes it; a game does not.

## Phases

### `oly::essentials2d::Propagation`

A phase of the fixed step, after `oly::app::Update` and before `oly::app::UpdateAfter`. It holds the system that writes `WorldTransform`. A game orders its own phases against it by this type ([Engine, loop and systems in C++](../cpp/engine-and-systems.md)).

## Systems and observers

| Name | Runs in | What it does |
|---|---|---|
| `propagateTransforms` | `Propagation` | writes the `WorldTransform` of every entity, each parent before its children |
| `rebuildHierarchy` | `RebuildDerived` | rebuilds the index of children from the `Parent` components, on the first frame |

The plugin also registers observers on the `World`: on add and on remove of `Parent`, on add of `WorldTransform` and on remove of `HasChildren`. A game that names a system `propagateTransforms` or `rebuildHierarchy` collides with these ([Engine, loop and systems in C++](../cpp/engine-and-systems.md)).

After a restore, `rebuildHierarchy` rebuilds the children index on the first frame, before the fixed steps of that frame.

## Functions

### `propagateFrom`

```cpp
void propagateFrom(ecs::World& world, std::span<const ecs::Entity> roots);
```

Recomputes at once the `WorldTransform` of each root and of its descendants, each parent before its children, with the same result as `propagateTransforms`. An entity with no `Position` or no `WorldTransform` is not written, and its children are still visited. Only the entities it writes are marked as changed.

Use it from an exclusive system, or where you own the `World`: it takes the `World` so that the index of children stays inside the plugin. It is for a system that moves roots after `Propagation` and wants the new `WorldTransform` in the same step. `propagateTransforms` recomputes those entities once more in the next step.

Two contract errors stop with `OLY_ASSERT`: a root that is dead (`propagateFrom e=<index>:<generation>: the root is dead`) and a root that has a `Parent` (`propagateFrom e=<index>:<generation>: the entity has a Parent, so it is not a root`). The header is `oly/essentials2d/plugin.hpp`.

## Limits

- `Position` implies `WorldTransform` on the `World` for the life of the `World`. After the `Engine` is destroyed, the observers are gone but the implication stays: a `Position` added later still brings a `WorldTransform` that nothing updates.
- The plugin installs once per `World`. Installing it on a `World` that had it installed, by a live `Engine` or a destroyed one, stops with `OLY_ASSERT` (`install type=oly::essentials2d::Plugin: the World already had it installed; essentials installs once per World`).

## In TypeScript

The game imports `essentials2d.generated.js` and passes its namespace to `loadRuntime` or `GameOptions.namespaces`. The keys of `spawn` values are qualified names:

```ts
import essentials2d, { Position } from "../schema/essentials2d.generated.js";

engine.world.spawn([Player, Position], { "essentials2d::Position": { x: 320, y: 180 } });
```

The plugin's systems are C++: `createEngine` installs them ([Engine, loop and systems in TypeScript](../typescript/engine-and-systems.md#runtimecreateengine)).
