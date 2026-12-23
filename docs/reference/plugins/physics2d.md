# physics2d

[Reference](../../README.md#reference) · [Plugins](README.md)

Moves entities by their velocity and finds the colliders that touch, in 2D: every fixed step, the `Position` of each entity with a `Body` advances by the `Body`'s velocity times the length of the step, and the plugin lists every pair of colliders that touch and emits an event when a pair starts or stops touching. A game asks it for raycasts, overlaps and points over the colliders. Solid colliders do not pass through each other: after detection, in the same step, the plugin separates them and removes the velocity that drives them together ([Contact response](#contact-response)).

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

### `Sensor`

```
tag Sensor
```

A collider with `Sensor` reports contacts and blocks nothing. A pair where either side is a `Sensor` is in `Contacts` and in the events, and the [contact response](#contact-response) does not correct it. `ColliderIndex` still sees sensors: a game filters them by layer. Adding or removing `Sensor` while the game runs is obeyed in the next step.

## Contact response

Colliders are solid by default. After `physics2d.detectContacts`, `physics2d.resolveContacts` separates the pairs that touch and removes the velocity that drives them together.

| Collider | Moved by the response | Blocks others |
|---|---|---|
| with `Body`, no `Parent` | yes | yes |
| without `Body` | never | yes |
| with a `Parent`, with or without `Body` | never | yes |
| with `Sensor` | never | never |

- **Immovable.** To make an entity immovable, leave `Body` out. A `Body` with zero velocity can be pushed.
- **Platforms.** A collider without `Body` that the game moves through `Position` (a moving platform) pushes bodies and is never pushed.
- **Hierarchy.** A pair whose sides reach the same root through `Parent` is reported and not corrected, so a body with a solid child collider is not pushed by its own child.
- **Filter.** A pair refused by `layer` and `mask` is not corrected.
- **Correction.** A pair separates by its depth minus the slop along the normal that `shapes2d::penetration` gives. A body against an immovable collider takes all of it; two bodies take half each. The depth is measured again with the displacement so far, in several passes, bodies against bodies first and then bodies against immovable colliders, deepest first.
- **Velocity.** Against an immovable collider the body loses the part of its velocity that goes into it and keeps the rest, so it slides. Between two bodies that approach, both normal velocities become their average (equal masses, no bounce). Bodies that already separate keep their velocity.
- **Writes.** Only a `Position` or a `Body` that changed is written. `physics2d.propagateCorrected` then recomputes the `WorldTransform` of the corrected bodies and of their descendants at once ([`essentials2d::propagateFrom`](essentials2d.md#propagatefrom)).

What each reader sees:

- `Contacts` and the events hold the pairs found by detection, before the correction. A pair that the correction separates was still a contact of this step.
- Handlers of `ContactBegan` and every system from `oly::app::UpdateAfter` on see the corrected `Position`, `Body` and `WorldTransform`. The velocity at impact is already gone.
- `ColliderIndex` holds the poses of detection.

## Resources

### `ColliderSettings`

```
resource ColliderSettings { cellSize: f32, penetrationSlop: f32 }
```

The side of a cell of the grid that finds the pairs that may touch. The plugin inserts it with `cellSize = 32` (`oly::physics2d::DefaultCellSize`). Choose a size about the size of the typical collider: a much smaller one makes a collider cover many cells, a much larger one puts many colliders in a cell. The size changes only the speed, never the result, so a game may overwrite it at any time with `world.resource<oly::physics2d::ColliderSettings>().cellSize = 16.0f`. It must be finite and greater than 0; anything else is a contract error.

`penetrationSlop` is the depth, in units of `Position`, that the contact response leaves on purpose, so a resting pair still overlaps in the next step and its contact does not flicker. The plugin inserts it with `0.01` (`oly::physics2d::DefaultPenetrationSlop`). Pick it far below what the player can see and above the rounding of the coordinates the game uses. With `0`, resting contacts may flicker. It must be finite and `>= 0`; anything else is a contract error that `physics2d.resolveContacts` reports with an `OLY_ASSERT`.

### `Contacts`

The pairs of colliders that touch, in C++ only (it is not in the schema and TypeScript does not see it). The plugin inserts it empty.

| Member | What it does |
|---|---|
| `std::span<const ContactPair> pairs() const` | every touching pair, sorted by the key of `first`, then the key of `second`; the key of an entity is `(index << 32) \| generation` and `first` is the entity with the lower key |
| `bool touching(Entity first, Entity second) const` | whether the pair touches, with the entities in either order; a binary search |

`Contacts` is complete from `oly::app::UpdateAfter` on. A system in `oly::app::Update` reads the list of the previous step. A `ContactPair` is `{first, second}` and compares with `==`.

A save holds `Contacts`, as the [C++ resource](../contract/save-and-restore.md#what-a-save-holds) `physics2d::Contacts`. A pair that was touching at the save emits no second `ContactBegan` after the restore, and one that stopped touching since emits its `ContactEnded` in the first step. A save of format version 3 or older has no contacts, so every pair that touches emits `ContactBegan` in the first step after its restore. A save whose contacts are damaged, or were written in a layout this build does not read, is refused.

### `ColliderIndex`

The read-only view of the colliders of the last `Collision`, in C++ only (it is not in the schema and TypeScript does not see it). It answers raycast, overlap and point questions. The plugin inserts it empty, and a game reaches it as `oly::app::Res<const oly::physics2d::ColliderIndex>`. It answers for shapes and rays; for many agents that look at each other, use [`PointGrid`](crowd2d.md).

| Method | What it does |
|---|---|
| `std::optional<RaycastHit> raycast(const shapes2d::Ray& ray, float maxDistance, uint32_t mask) const` | the nearest collider the ray hits within `maxDistance`, or no value |
| `void overlapping(const shapes2d::WorldCircle& shape, uint32_t mask, std::vector<ecs::Entity>& out) const` | appends every collider that overlaps the circle |
| `void overlapping(const shapes2d::Aabb& shape, uint32_t mask, std::vector<ecs::Entity>& out) const` | appends every collider that overlaps the box |
| `void overlapping(const shapes2d::Obb& shape, uint32_t mask, std::vector<ecs::Entity>& out) const` | appends every collider that overlaps the oriented box |
| `void overlapping(const shapes2d::WorldCapsule& shape, uint32_t mask, std::vector<ecs::Entity>& out) const` | appends every collider that overlaps the capsule |
| `void containing(float x, float y, uint32_t mask, std::vector<ecs::Entity>& out) const` | appends every collider whose shape contains the point |

`RaycastHit` is `{entity, distance, normalX, normalY}`: the collider, how far along the ray the hit is, and the outward unit normal of its shape there. The ray, `maxDistance` and the overlap are those of [`shapes2d::raycast`](shapes2d.md#raycast) and [`shapes2d::overlaps`](shapes2d.md#overlap): a ray needs a unit direction and a finite `maxDistance >= 0`, and shapes whose borders touch overlap. A ray whose origin is inside a collider or on its border does not hit that collider ([the origin-inside rule](shapes2d.md#raycast)).

- **Filter.** A query is not a collider, so the test is one-sided: a collider is seen when `(collider.layer & mask) != 0`. `UINT32_MAX` sees every collider.
- **Output.** The caller owns the vector. `overlapping` and `containing` append to it and never clear it, and each entity appears once. A vector that is reused makes a warm query allocate nothing.
- **Order.** The append order of `overlapping` and `containing` is unspecified, and it is the same for the same scene on any thread count. Sort the vector when you need an order.
- **Ties.** Two hits at the same distance resolve to the entity with the lower key.
- **When it answers.** `Collision` rebuilds the index from the poses of detection, so a collider may be off by the correction of that step. A system in `oly::app::UpdateAfter` sees the colliders of this step, and a system in `oly::app::Update` or `Physics` sees those of the previous step. Before the first `Collision` it holds the colliders that exist when `RebuildDerived` runs, in the first `frame` call and before the root machines start, at the poses of their `WorldTransform` ([Systems](#systems)). A collider spawned later, such as in the `onEnter` of a root machine, appears in the next `Collision`. An entity in an answer may be destroyed after the index was built, so check `World::isAlive` before you read it.
- **After a restore.** The index is not in a save. Until the next `Collision` the index of a restored game holds the saved poses, while the one of the game never saved holds the poses before the last contact response.
- **Errors.** A ray whose origin is not finite, a shape with a value that is not finite and a point that is not finite trigger `OLY_ASSERT`.
- **Threads.** Every method is `const` and shares no mutable state, so any number of systems, and the blocks of an `eachParallel`, may query at once through `Res<const ColliderIndex>`.

A sentry that looks along the x axis and remembers the first collider of layer 2 within 200 units, with `component Sentry { seen: entity }` in the game's `.oly`:

```cpp
#include <optional>

#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/physics2d/plugin.hpp"
#include "schema.generated.hpp"

void sentryLook(oly::app::Query<const oly::essentials2d::Position, game::Sentry> sentries, oly::app::Res<const oly::physics2d::ColliderIndex> colliders) {
  sentries.each([&](const oly::essentials2d::Position& position, game::Sentry& sentry) {
    const oly::shapes2d::Ray ray{position.x, position.y, 1.0f, 0.0f};
    const std::optional<oly::physics2d::RaycastHit> hit = colliders->raycast(ray, 200.0f, 2u);

    sentry.seen = hit ? hit->entity : oly::ecs::NullEntity;
  });
}

OLY_SYSTEM(sentryLook);
```

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&sentryLook>(oly::app::UpdateAfter{}, "sentryLook");
```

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

A phase of the fixed step, after [`oly::essentials2d::Propagation`](essentials2d.md#olyessentials2dpropagation) and before `oly::app::UpdateAfter`. It holds `physics2d.detectContacts`, so the contacts use the `WorldTransform` of the same step. It also holds `physics2d.resolveContacts` and `physics2d.propagateCorrected`. A game that lists the flush entries of the `Engine` finds one more.

## Systems

| Name | Runs in | What it does |
|---|---|---|
| `physics2d.rebuildColliderIndex` | `RebuildDerived`, after `rebuildHierarchy` | fills `ColliderIndex` once, with the colliders that exist before the root machines start, in a new game and in a restored one |

The system reads `WorldTransform`, `Collider`, the shapes and `ColliderSettings`, and writes `ColliderIndex`. It emits no event and leaves `Contacts` as it is. A game's system in `RebuildDerived` that reads `ColliderIndex`, that writes what this one reads or that takes the `World` needs a `before` or `after` against it. A `cellSize` that is not valid, or a collider whose bounds are not finite, stops the first `frame` with an `OLY_ASSERT`.

| Name | Runs in | What it does |
|---|---|---|
| `physics2d.integrate` | `Physics` | for each entity with `Position` and `Body`: `Position.x += Body.velocityX · fixedDeltaTime`, `Position.y += Body.velocityY · fixedDeltaTime` |

The system reads `Body` and writes `essentials2d::Position`.

| Name | Runs in | What it does |
|---|---|---|
| `physics2d.detectContacts` | `Collision` | poses every collider, finds the pairs that touch, replaces `Contacts` and emits `ContactBegan` and `ContactEnded` for the pairs that changed |

The system reads `WorldTransform`, `Collider` and the shapes, reads `ColliderSettings` and writes `Contacts`. It finds the candidate pairs with a hashed uniform grid, tests them with [`shapes2d::overlaps`](shapes2d.md#overlap) and makes no allocation once its buffers are warm. The result does not depend on the thread count, on the order the entities were spawned or on `cellSize`. A box is always tested as an oriented box.

| Name | Runs in | What it does |
|---|---|---|
| `physics2d.resolveContacts` | `Collision`, after `physics2d.detectContacts` | separates the solid pairs that touch and removes the velocity between them; writes `Position` and `Body` |
| `physics2d.propagateCorrected` | `Collision`, after `physics2d.resolveContacts` | recomputes the `WorldTransform` of the corrected bodies and of their descendants |

`resolveContacts` reads the touching pairs of detection, `ColliderSettings`, `Parent` and `Sensor`. It is serial, follows a fixed order, gives the same result on any thread count and makes no allocation once its buffers are warm. `propagateCorrected` is exclusive because [`propagateFrom`](essentials2d.md#propagatefrom) takes the `World`, so a game's system in `Collision` needs a `before` or `after` against it.

## Limits

- A body pushed into a wall it was not touching, by another body or by a platform, is inside that wall for one step: the response handles the pairs that detection found and corrects it in the next step.
- A dense crowd takes several steps to spread, and its spread follows the entity keys, so spawning the same scene in another order can change it.
- There is no mass, friction, restitution or rotation: two bodies share the correction half and half and the same normal velocity, and nothing spins.
- A collider with a `Parent` is never pushed.
- `physics2d.integrate` iterates a mutable `Position`, so it marks the `Position` of every `Body` as changed in each step, still ones included, and `propagateTransforms` recomputes them. Colliders without `Body` are not recomputed in a world at rest.
- There is no continuous collision: a collider that moves more than its size in one step can pass through another (tunneling).
- A collider that covers more than `MaxCellsPerCollider` (64) cells, or lies where a cell coordinate does not fit in 32 bits, is tested against every other collider instead of through the grid.
- `ColliderIndex` has no shape cast and no "all hits" raycast: `raycast` returns the nearest hit only.
- `ColliderIndex` holds only entities with a `Collider`.
- A ray walks the cells it crosses, to the edge of the grid or `maxDistance`, and tests every collider instead once it has walked as many cells as the colliders in the grid cover: a long ray through empty space costs more than a short one ([benchmark record](../benchmarks/physics2d/README.md#queries)).
- A ray that meets a box (`Obb`) at a grazing angle carries the rounding of the intersection itself, so an exact tie, or a hit at exactly `maxDistance`, on such a face is not guaranteed.
- On 100 000 colliders detection takes about 46 ms and extra threads do not help yet. The response is serial and, in a scene where every body is corrected in every step, adds about 60 ms: the numbers are in the [benchmark record](../benchmarks/physics2d/README.md) and its [Response](../benchmarks/physics2d/README.md#response) section.

```cpp
const oly::ecs::Entity rock = context.spawn(oly::essentials2d::Position{0.0f, 0.0f}, oly::physics2d::Body{40.0f, 0.0f});
```

## In TypeScript

The game imports `physics2d.generated.js` and passes its namespace to `loadRuntime` or `GameOptions.namespaces`:

```ts
import physics2d, { Body } from "../schema/physics2d.generated.js";

engine.world.spawn([Position, Body], { "essentials2d::Position": { x: 0, y: 0 }, "physics2d::Body": { velocityX: 40, velocityY: 0 } });
```

The generated module also has `Collider`, `Sensor`, `ColliderSettings`, `ContactBegan` and `ContactEnded`. `Contacts` and `ColliderIndex` are not visible from TypeScript.
