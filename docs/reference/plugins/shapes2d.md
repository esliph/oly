# shapes2d

[Reference](../../README.md#reference) · [Plugins](README.md)

Shapes in 2D: a circle, a box and a capsule, the world forms that posing them gives (a circle, an `Aabb`, an `Obb` and a capsule), and one component per shape kind that an entity carries. The geometry functions are C++ and work on plain values, with no `World`.

## Turn it on

`PLUGINS shapes2d` in `oly_add_game` ([CMake](../cmake.md)). It depends on [essentials2d](essentials2d.md): turning it on also turns `essentials2d` on, installed before it.

```cmake
oly_add_game(<target>
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${gameSources}
  DEPENDS ecs app input native_host
  PLUGINS shapes2d)
```

| | |
|---|---|
| CMake target | `oly::shapes2d`, an `INTERFACE` library |
| C++ namespace and headers | `oly::shapes2d`, `oly/shapes2d/geometry.hpp`, `oly/shapes2d/schema.generated.hpp` |
| install | none: the plugin has no `plugin.hpp`, so `setUpGame` installs nothing |
| qualified names | `shapes2d::<Name>` |
| TypeScript module | `shapes2d.generated.ts` |
| environments | `native` and `web` |

## Shapes

A local shape is measured in the space of its entity, before `WorldTransform`.

```
struct Circle { radius: f32 }
struct Box { halfWidth: f32, halfHeight: f32 }
struct Capsule { halfLength: f32, radius: f32 }
```

A world shape is the result of posing a local shape with a `WorldTransform`.

```
struct WorldCircle { centerX: f32, centerY: f32, radius: f32 }
struct Aabb { minX: f32, minY: f32, maxX: f32, maxY: f32 }
struct Obb { centerX: f32, centerY: f32, halfWidth: f32, halfHeight: f32, cosine: f32, sine: f32 }
struct WorldCapsule { startX: f32, startY: f32, endX: f32, endY: f32, radius: f32 }
```

- An `Obb` keeps the cosine and the sine of its world angle, not the angle.
- A capsule's segment lies on the local X axis, from `-halfLength` to `+halfLength`. `WorldCapsule` keeps its two ends.

## Components

```
component CircleShape { circle: Circle }
component BoxShape { box: Box }
component CapsuleShape { capsule: Capsule }
```

An entity carries at most one shape component: the plugin does not check it. A shape has no offset and is centered on its entity; a shape away from the origin of an entity goes on a child entity with `Parent`.

## In TypeScript

The game imports `shapes2d.generated.js` and gets the types and the components. The geometry functions are C++ only.
