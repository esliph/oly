# Oly — `shapes2d` plugin — design

Date: 2026-12-14. Written on `feature/plugins-improvements` at `5551ec2`. Outside the roadmap's phases
(`2026-11-24-aaa-roadmap-design.md`): the first step of an effort to improve the engine plugins. It owns no row of the
roadmap's acceptance matrix.

Marking as in the roadmap: **[user decision]**, **[author decision]**, **[fact]**, **[inference]**, **[hypothesis]**.

## 1. Intent

Render, physics and other plugins will each need geometric shapes: a collider, a drawn primitive, an area trigger, a
mouse pick. Today no plugin has a shape **[fact]**: `physics2d` only integrates `Body { velocityX, velocityY }` into
`Position` (`plugins/physics2d/native/src/plugin.cpp`), `render2d` does not exist yet (roadmap phase 6b), and the Enxame
keeps loose radii in its resources (`hitRadius`, `separationRadius`) over its own spatial hash
(`games/enxame/native/combat.cpp`, `horde.cpp`).

The `shapes2d` plugin centralizes the shapes so that every plugin speaks the same geometry, instead of each one
declaring its own circle **[user decision]**. It has two layers **[user decision]**:

1. **Geometry vocabulary:** value types and pure functions (`overlaps`, `contains`, `bounds`) with no ECS.
2. **Optional shape components:** an entity carries a shape, placed in the world by its `WorldTransform`. Each consumer
   decides which shape it reads, so "collides as" and "draws as" stay separate: a sprite may have a smaller hitbox.

The first real consumer will be collision in `physics2d` **[user decision]**. That collision is **not** part of this
work **[user decision]**: this work delivers only the plugin, and the API is validated by tests that exercise the uses
collision will need (pair overlap and the world bounds of a posed shape).

## 2. Goals, non-goals, anti-goals

Goals:

- An engine plugin `shapes2d` in `plugins/shapes2d/`, depending on `essentials2d`.
- Four shapes: circle, AABB, OBB and capsule **[user decision]**.
- Exact overlap tests for the 10 pairs of those four shapes, `contains(shape, point)` and `bounds(shape) -> Aabb`.
- Three components, one per shape kind, which a game or a plugin attaches to an entity.
- Reference docs and a `CHANGELOG.md` entry, since all of this is public API.

Non-goals:

- Collision detection or response in `physics2d`, a broadphase, contact events: the next work.
- Drawing shapes (`render2d`, debug draw).
- Convex polygons, ellipses, shapes in 3D (`shapes3d` stays possible by the name).
- Changing the Enxame to use shapes.
- Geometry functions in TypeScript (web lags one phase; see §5.7).

Anti-goals (a failure even if it works):

- A shape representation that forces a `switch` per entity in the consumer's hot loop.
- Geometry that depends on the ECS: the vocabulary layer must be usable on plain values, in tests and in other plugins.
- Approximate overlap tests (sampling, iterations with a tolerance) presented as exact.

## 3. Constraints

- **[fact]** Plugin rules (`CLAUDE.md`, `docs/explanation/architecture/plugins.md`): `engine/` never depends on
  `plugins/`; a plugin includes only public headers of the modules and plugins it declares; its own CMake target; its
  `.oly` reaches `oly-schema` as an argument; no game names in `plugins/`.
- **[fact]** The schema has `struct`, `enum` and fixed arrays, no union (`engine/schema/format/corpus`). A plugin's
  `.oly` may name the types of the plugins it declares, so `physics2d` can later write a field of type
  `shapes2d::Circle` (`plugins.md`, "What a file may name").
- **[fact]** `essentials2d::WorldTransform` is `{ x, y, angle, scaleX, scaleY }`; `Rotation.angle` is in radians.
- **[fact]** `oly_add_engine_plugin` stops configure when the plugin has no `src/*.cpp`
  (`cmake/OlyPlugin.cmake:121-122`); a public plugin with no sources is an `INTERFACE` library; a plugin with no
  `plugin.hpp` has no install (`OlyPlugin.cmake:189`).
- Code style: `docs/reference/contributor/code-style.md`; public API changes update `docs/` and `CHANGELOG.md`
  following `docs/reference/contributor/docs-style.md`.

## 4. Approaches

The common base of all three: shapes are `struct`s in `shapes2d.oly`, generated alike for C++ and TS, and the
functions are C++.

| | Approach | Gains | Pays |
|---|---|---|---|
| A | One component per shape kind (`CircleShape`, `BoxShape`, `CapsuleShape`) | each query reads a homogeneous column, no branch per entity; the pair function is picked statically from the query types; fits the archetype ECS | "any shape" takes N queries; an entity could carry two shape components |
| B | One `Shape { kind: ShapeKind, ... }` component, enum plus the superset of fields | one query covers every shape; changing shape does not change archetype | a `switch` per entity, mispredicted when shapes mix **[hypothesis, not measured]**; fields that do not apply to `kind` sit in the column unchecked; each entity pays the largest shape |
| C | No components now, only structs and functions | lowest risk of a wrong component API | contradicts the two-layer intent |

**Chosen: A [user decision].** Homogeneous columns match the project's performance rule, and changing an entity's shape
at run time is rare in collision. B would be reconsidered if a consumer needs to change shapes often or to iterate all
shapes in one pass and measurement shows the N queries cost more than the branch.

## 5. Design

### 5.1 Plugin layout

```
plugins/shapes2d/
  shapes2d.oly
  native/
    CMakeLists.txt
    include/oly/shapes2d/geometry.hpp
    tests/CMakeLists.txt
    tests/*.cpp
```

`oly_add_engine_plugin(NAME shapes2d SCHEMA ... DEPENDS ecs PLUGINS essentials2d)`, added to `plugins/CMakeLists.txt`
for every environment (it has nothing native only).

No `plugin.hpp`, no systems, no install **[author decision]**: no consumer needs a per-frame derived value yet (a world
AABB component would come with the broadphase in `physics2d`). This needs one build change **[author decision]**:
`oly_add_engine_plugin` accepts an engine plugin with no `src/*.cpp` as an `INTERFACE` library, like a public plugin; the
error stays only for an engine plugin that has a `plugin.hpp` and no sources. `docs/explanation/architecture/plugins.md`
and `docs/reference/cmake.md` change with it. The alternative, a `.cpp` holding the pair functions, was rejected
because it puts a non-inlinable call in the future collision's inner loop.

### 5.2 Schema (`shapes2d.oly`)

Local shapes, measured in the entity's space before `WorldTransform`:

```
struct Circle { radius: f32 }
struct Box { halfWidth: f32, halfHeight: f32 }
struct Capsule { halfLength: f32, radius: f32 }

component CircleShape { circle: Circle }
component BoxShape { box: Box }
component CapsuleShape { capsule: Capsule }
```

World shapes, the results of posing a local shape:

```
struct WorldCircle { centerX: f32, centerY: f32, radius: f32 }
struct Aabb { minX: f32, minY: f32, maxX: f32, maxY: f32 }
struct Obb { centerX: f32, centerY: f32, halfWidth: f32, halfHeight: f32, cosine: f32, sine: f32 }
struct WorldCapsule { startX: f32, startY: f32, endX: f32, endY: f32, radius: f32 }
```

- The capsule's segment lies on the local X axis, from `-halfLength` to `+halfLength`; the world form keeps the two
  segment ends, which is what the distance tests use **[author decision]**.
- An `Obb` keeps its rotation as `cosine` and `sine` of the world angle, not the angle **[author decision]**: `pose`
  pays `std::sin`/`std::cos` once per entity, and `overlaps` and `contains`, which run per pair in the future
  collision's loop, pay none. No component holds an `Obb`, so no inspector shows these fields.
- A `Box` is posed as an `Obb`. Overlap functions take `Aabb` too, because `bounds` returns one and a broadphase compares
  them; a consumer that knows its box never rotates may pose it as an `Aabb` directly (§5.3).
- Field and type names are a proposal the builder may adjust to the glossary; the split local/world is not.

### 5.3 Geometry functions (`oly/shapes2d/geometry.hpp`)

Free functions in `oly::shapes2d`, `inline` and `constexpr` where the standard library allows (`std::sqrt`,
`std::sin` and `std::cos` are not `constexpr` in C++20) **[author decision]**:

- **Posing:** `pose(const Circle&, const essentials2d::WorldTransform&) -> WorldCircle`, likewise `Box -> Obb` and
  `Capsule -> WorldCapsule`, plus `poseAxisAligned(const Box&, const WorldTransform&) -> Aabb`, which ignores `angle`.
- **Bounds:** `bounds(...) -> Aabb` for each world shape.
- **Point containment:** `contains(worldShape, x, y) -> bool` for each world shape.
- **Overlap:** `overlaps(a, b) -> bool` for the 10 unordered pairs of `WorldCircle`, `Aabb`, `Obb`, `WorldCapsule`, with
  both argument orders available (the reversed order forwards).

Rules **[author decision]**:

- **Scale.** A box scales per axis (`halfWidth * |scaleX|`, `halfHeight * |scaleY|`). A circle's radius scales by
  `max(|scaleX|, |scaleY|)`, because an ellipse is out of scope; the bigger circle never misses an overlap the sprite
  shows. A capsule's half length scales by `|scaleX|` and its radius by `|scaleY|`. A negative scale mirrors, and a
  mirrored shape is the same set of points, so the absolute value is enough.
- **Touching counts.** Shapes are closed sets: two shapes whose borders touch overlap, a point on the border is
  contained.
- **No offset.** A shape is centered on its entity. A shape away from the entity's origin goes on a child entity with
  `Parent`, which `WorldTransform` already places.
- **One shape component per entity** is a documented contract, not enforced here: no system of `shapes2d` reads the
  components. The future `Collider` validates it with `OLY_ASSERT`.
- **Degenerate shapes.** A zero radius, a zero half extent or a zero half length is valid (a point, a segment, a
  circle). Negative sizes are a precondition violation, checked by `OLY_ASSERT` in `pose`.
- **Exact tests.** Every pair uses a closed form: distances between points, segments and boxes, and the separating axis
  test for box against box (4 axes for `Obb`–`Obb`). No iteration, no GJK.

### 5.4 Tests

With the `add-test-case` skill, in `plugins/shapes2d/native/tests/`:

- Every pair of `overlaps`, in both argument orders, in the cases separated, touching, overlapping and one inside the
  other.
- `contains` on the inside, on the border and outside, for each world shape.
- `pose` and `bounds` under rotation (0, a quarter turn, an arbitrary angle), non-uniform scale and negative scale.
- One test that spawns entities with `Position`, `Rotation`, `Scale` and a shape component, runs propagation and checks
  `bounds(pose(shape, worldTransform))`: the path collision will take.
- A death case for a negative size.

### 5.5 Docs

- `docs/reference/plugins/shapes2d.md`, in the form of the other plugin pages, and its row in
  `docs/reference/plugins/README.md`.
- Glossary rows for the shape terms (`docs/reference/glossary.md`).
- `plugins.md` and `cmake.md` for the engine plugin with no sources.
- `CHANGELOG.md`, `## Unreleased`.

### 5.6 Who uses it next

`physics2d` will declare `PLUGINS shapes2d`, query `(WorldTransform, CircleShape)`, `(WorldTransform, BoxShape)` and
`(WorldTransform, CapsuleShape)`, pose each, and test pairs. That work decides the collider component, the broadphase and
the events.

### 5.7 Web

The TS client receives the generated types and components like any plugin's. The functions stay in C++ in this work
**[author decision]**; a TS port waits for a web consumer.

## 6. Left to the builder

- The closed-form algorithm of each pair, and how the pairs share helpers (segment–segment distance, point–box
  distance).
- Float comparison details in the tests, as long as "touching counts" holds for exactly representable inputs.
- Whether `pose` takes the whole `WorldTransform` or its fields.
- The exact text of the docs and the glossary rows.
