# physics2d

[Reference](../../README.md#reference) · [Plugins](README.md)

Moves entities by their velocity and finds the colliders that touch, in 2D: every fixed step, the `Position` of each entity with a `Body` advances by the `Body`'s velocity times the length of the step, and the plugin lists every pair of colliders that touch and emits an event when a pair starts or stops touching. It does not move colliders apart.

## Turn it on

`PLUGINS physics2d` in `oly_add_game` ([CMake](../cmake.md)). It depends on [essentials2d](essentials2d.md) and [shapes2d](shapes2d.md): turning it on also turns both on, installed before it.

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

### `Collider`

```
component Collider { layer: u32, mask: u32 }
```

Marks the entity as a collider. The entity also has exactly one of [`CircleShape`, `BoxShape`, `CapsuleShape`](shapes2d.md#components): two or none is a contract error, and `physics2d.detectContacts` stops with an `OLY_ASSERT` that names the entity. The shape is posed with the entity's `WorldTransform`, so an entity with no `Position` has no `WorldTransform` and is not a collider.

`layer` is a bit set of the groups the collider belongs to and `mask` a bit set of the groups it accepts. A pair is tested only when both accept each other: `(a.layer & b.mask) != 0 && (b.layer & a.mask) != 0`. `Collider{UINT32_MAX, UINT32_MAX}` accepts every collider.

## Resources

### `ColliderSettings`

```
resource ColliderSettings { cellSize: f32 }
```

The side of a cell of the grid that finds the pairs that may touch. The plugin inserts it with `cellSize = 32` (`oly::physics2d::DefaultCellSize`). Choose a size about the size of the typical collider: a much smaller one makes a collider cover many cells, a much larger one puts many colliders in a cell. The size changes only the speed, never the result, so a game may overwrite it at any time with `world.resource<oly::physics2d::ColliderSettings>().cellSize = 16.0f`. It must be finite and greater than 0; anything else is a contract error.

### `Contacts`

The pairs of colliders that touch, in C++ only (it is not in the schema and TypeScript does not see it). The plugin inserts it empty.

| Member | What it does |
|---|---|
| `std::span<const ContactPair> pairs() const` | every touching pair, sorted by the key of `first`, then the key of `second`; the key of an entity is `(index << 32) \| generation` and `first` is the entity with the lower key |
| `bool touching(Entity first, Entity second) const` | whether the pair touches, with the entities in either order; a binary search |

`Contacts` is complete from `oly::app::UpdateAfter` on. A system in `oly::app::Update` reads the list of the previous step. A `ContactPair` is `{first, second}` and compares with `==`.

## Events

### `ContactBegan` and `ContactEnded`

```
event ContactBegan { first: entity, second: entity }
event ContactEnded { first: entity, second: entity }
```

`ContactBegan` is emitted in the step where a pair starts touching and `ContactEnded` in the step where it stops; nothing is emitted while the pair keeps touching. Inside one step the events come ordered by the keys of the pair. A handler runs in the event rounds right after `Collision`, so it already sees the `Contacts` of that step.

A pair ends when the colliders part, when one entity loses its `Collider` and when one is destroyed: a `ContactEnded` may name a dead entity, so a handler checks `World::isAlive` before it reads the entity. An index that is recycled has a new generation, so the new entity is a new contact: the old pair ends and, if the new entity touches the same partner, `ContactBegan` is emitted. Changing `cellSize` emits nothing.

## Phases

### `oly::physics2d::Physics`

A phase of the fixed step, after `oly::app::Update` and before [`oly::essentials2d::Propagation`](essentials2d.md#olyessentials2dpropagation). A `Position` that `Physics` changes reaches `WorldTransform` in the same step.

### `oly::physics2d::Collision`

A phase of the fixed step, after [`oly::essentials2d::Propagation`](essentials2d.md#olyessentials2dpropagation) and before `oly::app::UpdateAfter`. It holds `physics2d.detectContacts`, so the contacts use the `WorldTransform` of the same step. A game that lists the flush entries of the `Engine` finds one more.

## Systems

| Name | Runs in | What it does |
|---|---|---|
| `physics2d.integrate` | `Physics` | for each entity with `Position` and `Body`: `Position.x += Body.velocityX · fixedDeltaTime`, `Position.y += Body.velocityY · fixedDeltaTime` |

The system reads `Body` and writes `essentials2d::Position`.

| Name | Runs in | What it does |
|---|---|---|
| `physics2d.detectContacts` | `Collision` | poses every collider, finds the pairs that touch, replaces `Contacts` and emits `ContactBegan` and `ContactEnded` for the pairs that changed |

The system reads `WorldTransform`, `Collider` and the shapes, reads `ColliderSettings` and writes `Contacts`. It finds the candidate pairs with a hashed uniform grid, tests them with [`shapes2d::overlaps`](shapes2d.md#overlap) and makes no allocation once its buffers are warm. The result does not depend on the thread count, on the order the entities were spawned or on `cellSize`. A box is always tested as an oriented box.

## Limits

- There is no response: the plugin does not push colliders apart or change a `Position`.
- There is no continuous collision: a collider that moves more than its size in one step can pass through another (tunneling).
- A collider that covers more than `MaxCellsPerCollider` (64) cells, or lies where a cell coordinate does not fit in 32 bits, is tested against every other collider instead of through the grid.
- On 100 000 colliders the step takes about 46 ms and extra threads do not help yet; the numbers are in the [benchmark record](../benchmarks/physics2d/README.md).

```cpp
const oly::ecs::Entity rock = context.spawn(oly::essentials2d::Position{0.0f, 0.0f}, oly::physics2d::Body{40.0f, 0.0f});
```

## In TypeScript

The game imports `physics2d.generated.js` and passes its namespace to `loadRuntime` or `GameOptions.namespaces`:

```ts
import physics2d, { Body } from "../schema/physics2d.generated.js";

engine.world.spawn([Position, Body], { "essentials2d::Position": { x: 0, y: 0 }, "physics2d::Body": { velocityX: 40, velocityY: 0 } });
```

The generated module also has `Collider`, `ColliderSettings`, `ContactBegan` and `ContactEnded`. `Contacts` is not visible from TypeScript.
