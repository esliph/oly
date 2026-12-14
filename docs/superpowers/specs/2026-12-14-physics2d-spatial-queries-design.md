# Oly — `physics2d` raycast and spatial queries — design

Date: 2026-12-14. Written on `feature/plugins-improvements` at `34ca2de`, after the collision detection of
`2026-12-14-physics2d-collision-design.md` landed. Outside the roadmap's phases (`2026-11-24-aaa-roadmap-design.md`):
the third step of the effort to improve the engine plugins. It owns no row of the roadmap's acceptance matrix.

Marking as in the roadmap: **[user decision]**, **[author decision]**, **[fact]**, **[inference]**, **[hypothesis]**.

## 1. Intent

A game asks questions about space: what does a bullet or a line of sight hit first, which entities are inside an area
of effect, what is under the mouse. Today no plugin answers them **[fact]**: `shapes2d` has `overlaps` and `contains`
but no ray, and `physics2d` builds a uniform grid of every collider each step (`plugins/physics2d/native/src/broadphase.hpp`)
only to find contact pairs; the grid stays in the private `DetectionScratch` resource until the next step and nobody
outside reads it. The Enxame answers these questions with its own `SpatialHash::forEachWithin`
(`games/enxame/native/combat.cpp`, `horde.cpp`).

This work adds raycast and spatial queries over the colliders **[user decision]**, and they must stay fast with
thousands of queries per step **[user decision]**. The queries read the grid `physics2d` already builds, instead of a
second index **[user decision]**.

## 2. Goals, non-goals, anti-goals

Goals:

- In `shapes2d`: a ray type and an exact ray test against each world shape (circle, AABB, OBB, capsule), returning the
  distance and the surface normal. Pure geometry, no ECS.
- In `physics2d`: a public read-only resource over the step's colliders with three queries, each filtered by a mask:
  - raycast: the nearest collider a ray hits within a maximum distance;
  - overlap: every collider whose shape overlaps a given world shape;
  - point: every collider whose shape contains a point.
- Thousands of queries per step: each query is `const`, allocates nothing when warm and is safe to call from many
  threads at once, so a game runs them inside `eachParallel`.
- A result that is the same on any thread count.
- A benchmark and reference docs, glossary rows and a `CHANGELOG.md` entry, since all of this is public API.

Non-goals:

- Queries over shapes without a `Collider` (a game that needs them adds a `Collider`).
- Shape casts (sweeping a shape along a ray), "all hits along a ray", nearest-neighbour queries.
- A BVH or any second index.
- Queries in TypeScript (web lags one phase).
- Changing the Enxame to use the queries.
- Collision response.

Anti-goals (a failure even if it works):

- A query that allocates, locks or writes shared state, so that queries cannot run in parallel.
- A second index built every step, paying again what the grid already pays.
- A query cost that grows with the total number of colliders in an evenly spread scene (except for the large-collider
  list, §5.4).
- A result set, or a raycast pick, that depends on thread count, spawn order or hash iteration order, or a raycast that
  picks between two hits at the same distance by chance. The append order of `overlapping` and `containing` may follow
  spawn order (§5.2); it never follows thread count.
- An approximate ray test presented as exact.

## 3. Constraints

- **[fact]** Plugin rules (`CLAUDE.md`, `docs/explanation/architecture/plugins.md`): `engine/` never depends on
  `plugins/`; a plugin includes only public headers of what it declares; no game names in `plugins/`.
- **[fact]** `physics2d` already depends on `shapes2d` (`plugins/physics2d/native/CMakeLists.txt`).
- **[fact]** The grid is hashed (`UniformGrid`, `broadphase.cpp`): entries `(cellX, cellY, collider)` counting-sorted
  into `bit_ceil(2 × entries)` buckets; a collider covering more than `MaxCellsPerCollider` (64) cells, or with a cell
  coordinate out of range, goes to a "large" list instead. The collider data is SoA (`ColliderSet`): entity, layer,
  mask, AABB, kind and an index into one array per world shape kind.
- **[fact]** The grid and `ColliderSet` are built in the `Collision` phase, after `essentials2d::Propagation` and before
  `app::UpdateAfter`, and live in `DetectionScratch` until the next `Collision` (`plugin.cpp`).
- **[fact]** `ColliderSettings::cellSize` may change at any time, so the grid must remember the size it was built with.
- **[fact]** "query" already names the ECS query in the glossary (`docs/reference/glossary.md`), so the new API must not
  be called a query in code.
- Code style: `docs/reference/contributor/code-style.md`; public API changes update `docs/` and `CHANGELOG.md`
  following `docs/reference/contributor/docs-style.md`.

## 4. Approaches

| | Approach | Gains | Pays |
|---|---|---|---|
| A | Public read-only queries over the grid `physics2d` already builds in `Collision` | no second build; the same colliders and masks the contacts use | only entities with a `Collider`; the answer is the one of the last `Collision` |
| B | A new `spatial2d` plugin with its own index over every entity with a shape | sees shapes without a `Collider`; fresh at any phase it rebuilds in | a second build every step and a second copy of the broadphase |
| C | A BVH instead of the grid | better for long rays and colliders of very different sizes | a new structure to write and maintain, with no measurement that the grid is the bottleneck |

**Chosen: A [user decision].** It reuses a cost already paid every step. B would be reconsidered when a consumer needs
shapes without a `Collider`; C when the benchmark shows long rays or mixed sizes slow on the grid.

## 5. Design

### 5.1 `shapes2d`: rays

Schema (`shapes2d.oly`) **[author decision]**:

```
struct Ray { originX: f32, originY: f32, directionX: f32, directionY: f32 }
struct RayHit { distance: f32, normalX: f32, normalY: f32 }
```

In `geometry.hpp`, one overload per world shape **[author decision]**:

```cpp
std::optional<RayHit> raycast(const Ray& ray, float maxDistance, const WorldCircle& circle);
std::optional<RayHit> raycast(const Ray& ray, float maxDistance, const Aabb& box);
std::optional<RayHit> raycast(const Ray& ray, float maxDistance, const Obb& box);
std::optional<RayHit> raycast(const Ray& ray, float maxDistance, const WorldCapsule& capsule);
```

Rules **[author decision]**:

- The direction has unit length (an `OLY_ASSERT` with a tolerance), so `distance` is in world units and the hit point
  is `origin + direction × distance`. `maxDistance` is finite and `>= 0`; anything else is a contract violation.
- A hit is a point of the shape's boundary at distance `t` with `0 <= t <= maxDistance`, the first one along the ray.
  The normal has unit length and points out of the shape.
- **A ray whose origin is inside the shape (or on its boundary) does not hit that shape.** This is the Box2D rule: a
  shooter casting from inside its own collider does not hit itself, so the query needs no "ignore this entity"
  parameter. To ask "is this point inside?", use `contains`.
- A ray that only grazes a shape (tangent) hits it, matching the inclusive `overlaps`.
- Methods: circle by the quadratic, AABB by slabs, OBB by moving the ray into the box's frame and using slabs, capsule
  as the nearest hit among the two end circles and the box between them in the capsule's frame. Exact in `float`, no
  iteration.

### 5.2 `physics2d`: the `ColliderIndex` resource

A C++ resource in `plugin.hpp`, like `Contacts` (not schema) **[author decision]**. The name avoids "query" (§3).

```cpp
struct RaycastHit {
  ecs::Entity entity;
  float distance;
  float normalX;
  float normalY;
};

class ColliderIndex {
 public:
  // The nearest collider the ray hits within maxDistance whose layer meets mask.
  std::optional<RaycastHit> raycast(const shapes2d::Ray& ray, float maxDistance, uint32_t mask) const;

  // Append every collider whose layer meets mask and whose shape overlaps the given world shape. Each entity once.
  void overlapping(const shapes2d::WorldCircle& shape, uint32_t mask, std::vector<ecs::Entity>& out) const;
  void overlapping(const shapes2d::Aabb& shape, uint32_t mask, std::vector<ecs::Entity>& out) const;
  void overlapping(const shapes2d::Obb& shape, uint32_t mask, std::vector<ecs::Entity>& out) const;
  void overlapping(const shapes2d::WorldCapsule& shape, uint32_t mask, std::vector<ecs::Entity>& out) const;

  // Append every collider whose layer meets mask and whose shape contains the point.
  void containing(float x, float y, uint32_t mask, std::vector<ecs::Entity>& out) const;
};
```

Rules **[author decision]**:

- **Filter.** A query is not a collider, so the test is one-sided: a collider is seen when
  `(collider.layer & mask) != 0`. `UINT32_MAX` sees every collider.
- **Output.** The caller owns the vector and reuses it, so a warm query allocates nothing; the query appends and never
  clears. A template visitor was rejected: it would put the grid's internals in the public header, and the per-query
  call cost is small next to the walk over the cells **[inference]**.
- **Order.** `overlapping` and `containing` append in an order that is unspecified but the same for the same scene on
  any thread count (gather is in block order, the grid is deterministic). A caller that needs an order sorts.
- **Raycast ties.** Two hits at the same distance resolve to the lower entity key `(index << 32) | generation`.
- **When it answers.** The index is rebuilt in `Collision`. A system in `UpdateAfter` sees this step's colliders; a
  system in `Update` or `Physics` sees the previous step's, as `Contacts` does. Before the first `Collision` it is
  empty. An entity in a result may have been destroyed since; the docs say so.
- **Threads.** Every method is `const` and touches no shared mutable state, so any number of systems and parallel
  blocks may query at once. The scheduler sees the access through `Res<const ColliderIndex>`.

### 5.3 Who owns the grid

`ColliderIndex` owns the `ColliderSet`, the `UniformGrid` and the cell size it was built with; `DetectionScratch` keeps
only the candidate lists and the touching pairs **[author decision]**. `detectContacts` takes `Res<ColliderIndex>`
instead of reading the grid from the scratch, through a friend access class as `Contacts` does. To keep the internal
types out of the public header, `ColliderIndex` holds them behind one `std::unique_ptr` to an internal state type:
one indirection per query, not per cell **[inference]**. If the benchmark shows that indirection matters, the builder
may move the types into a `detail` header instead.

The grid gains what the queries need **[author decision]**:

- the cell size and the bucket mask of the last build;
- the AABB of all binned colliders, so a ray is clipped to it before walking cells (a ray in empty space ends at once,
  and the walk is bounded even for a long `maxDistance`);
- a lookup of the bucket of a cell: hash it, then scan the bucket's entries for that `(cellX, cellY)`.

### 5.4 How each query walks the grid

- **Raycast.** Clip the ray to the binned AABB and to `maxDistance`, then walk the cells it crosses with a DDA
  (Amanatides–Woo). In each cell: for each entry of that cell, test the mask, then the ray against the collider's AABB
  (slab), then `shapes2d::raycast` against its world shape, picked by its kind. Keep the nearest hit. Stop when the
  nearest hit is no farther than where the ray leaves the current cell. A collider in many cells may be tested more than
  once; that changes no result. The stop test is strict (the nearest hit is nearer than the cell's exit), so a hit at
  exactly the exit distance in the next cell is still found and the tie rule of §5.2 holds; a test covers it. Then test
  the large list in full and keep the nearest.
- **Overlap.** Take the world AABB of the query shape (`shapes2d::bounds`) and visit each cell it covers. For each
  entry: mask, AABB test, then report it only from the cell that holds the minimum corner of the intersection of the two
  AABBs — the same rule the pair finder uses, so each entity comes out once with no memory of what was seen — then the
  exact `shapes2d::overlaps`. The query walks the cells unless it covers more cells than there are binned entries; only
  then does it scan the `ColliderSet` linearly, which is cheaper there. So the cost is bounded by the smaller of the two
  and never jumps to a full scan for a medium area of effect **[author decision, after the builder check]**. Then the
  large list in full.
- **Point.** One cell, no dedupe; then the large list. `shapes2d::contains` is the exact test.
- The exact test picks the shape kind with a `switch` per candidate. That is one branch per candidate that survived the
  AABB test, not per entity of a game loop **[inference]**.

### 5.5 Tests

With the `add-test-case` skill.

`plugins/shapes2d/native/tests/`, for each of the four world shapes:

- hit from each side with the right distance and outward unit normal; miss; tangent hit; hit exactly at `maxDistance`
  and just beyond it; origin inside and on the boundary (no hit); rotated OBB; capsule hit on an end circle and on the
  side; zero-radius circle and zero-length capsule.
- death cases: direction not of unit length, negative and non-finite `maxDistance`.

`plugins/physics2d/native/tests/`, through the engine:

- raycast: the nearest of several colliders; the mask skips one; a collider in many cells; a large collider; a ray
  that starts inside a collider passes it and hits the next; a ray in empty space; a tie resolved by entity key.
- overlap: each of the four query shapes; a collider spanning many cells comes out once; a query AABB over the cell
  limit; the mask.
- point: inside, outside, on a shared edge of two colliders.
- timing: a system in `UpdateAfter` sees this step's position, one in `Update` the previous step's.
- determinism: the same scene and queries over 1 and 8 threads give the same results in the same order.
- thousands of queries inside an `eachParallel`, warm, allocate nothing.
- `ColliderSettings::cellSize` changed between steps: queries use the size the grid was built with.

### 5.6 Benchmark

In `plugins/physics2d/native/bench/`, recorded in `docs/reference/benchmarks/physics2d/` **[author decision]**:

- 100 000 colliders spread evenly; per step, 10 000 raycasts of a few cells and 10 000 overlaps of about one collider's
  size, on 1 thread and on the machine's threads, against a brute-force scan of all colliders (measured at a smaller N
  and said so).
- One long-ray case (across the whole scene), to show where the grid starts to lose and feed the BVH condition of §4.
- One wide overlap case (an area of about 10 × 10 cells), to report the cost of a large area of effect.

There is no pass target; the work reports the numbers, like the earlier benchmark records **[author decision]**.

### 5.7 Docs

- `docs/reference/plugins/shapes2d.md`: `Ray`, `RayHit`, `raycast` and its rules.
- `docs/reference/plugins/physics2d.md`: `ColliderIndex`, `RaycastHit`, the filter, the order, when it answers.
- Glossary rows for raycast, ray hit and collider index.
- `CHANGELOG.md`, `## Unreleased`.

### 5.8 Web

`Ray` and `RayHit` reach TypeScript as generated types. `ColliderIndex` is C++ only, as `Contacts` is **[author decision]**.

## 6. Left to the builder

- The exact DDA code and how a cell's entries are found in a bucket.
- The tolerance of the unit-length assert on the direction.
- Whether `ColliderIndex` also exposes a short-circuit form ("is anything there?") if a test or the benchmark shows a
  need.
- The spelling of names, and whether the schema grammar accepts what §5.1 proposes.
