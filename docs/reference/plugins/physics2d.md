# physics2d

[Reference](../../README.md#reference) · [Plugins](README.md)

Moves entities by their velocity, in 2D: every fixed step, the `Position` of each entity with a `Body` advances by the `Body`'s velocity times the length of the step.

## Turn it on

`PLUGINS physics2d` in `oly_add_game` ([CMake](../cmake.md)). It depends on [essentials2d](essentials2d.md): turning it on also turns `essentials2d` on, installed before it.

```cmake
oly_add_game(<target>
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${gameSources}
  DEPENDS ecs app input native_host
  PLUGINS physics2d)
```

| | |
|---|---|
| CMake target | `oly::physics2d` |
| C++ namespace and headers | `oly::physics2d`, `oly/physics2d/plugin.hpp`, `oly/physics2d/schema.generated.hpp` |
| qualified names | `physics2d::<Name>` |
| TypeScript module | `physics2d.generated.ts` |
| environments | `native` and `web` |

## Components

### `Body`

```
component Body { velocityX: f32, velocityY: f32 }
```

The velocity of the entity, in units of `Position` per second. An entity with a `Body` and no `Position` does not move.

## Phases

### `oly::physics2d::Physics`

A phase of the fixed step, after `oly::app::Update` and before [`oly::essentials2d::Propagation`](essentials2d.md#olyessentials2dpropagation). A `Position` that `Physics` changes reaches `WorldTransform` in the same step.

## Systems

| Name | Runs in | What it does |
|---|---|---|
| `physics2d.integrate` | `Physics` | for each entity with `Position` and `Body`: `Position.x += Body.velocityX · fixedDeltaTime`, `Position.y += Body.velocityY · fixedDeltaTime` |

The system reads `Body` and writes `essentials2d::Position`.

```cpp
const oly::ecs::Entity rock = context.spawn(oly::essentials2d::Position{0.0f, 0.0f}, oly::physics2d::Body{40.0f, 0.0f});
```

## In TypeScript

The game imports `physics2d.generated.js` and passes its namespace to `loadRuntime` or `GameOptions.namespaces`:

```ts
import physics2d, { Body } from "../schema/physics2d.generated.js";

engine.world.spawn([Position, Body], { "essentials2d::Position": { x: 0, y: 0 }, "physics2d::Body": { velocityX: 40, velocityY: 0 } });
```
