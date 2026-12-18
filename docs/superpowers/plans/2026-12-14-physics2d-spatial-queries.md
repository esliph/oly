# physics2d raycast and spatial queries Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A game asks `physics2d` which collider a ray hits first, which colliders overlap a shape and which contain a point, thousands of times per step, from many threads, with a result that does not depend on the thread count.

**Architecture:** `shapes2d` gains `Ray`, `RayHit` and an exact `raycast` per world shape. `physics2d` moves the `ColliderSet` and the `UniformGrid` it already builds in `Collision` out of the private `DetectionScratch` into a public read-only resource `ColliderIndex` (internals behind one `std::unique_ptr`). Its `const` methods walk the grid: a DDA for the ray, the covered cells with the pair finder's report-cell rule for an overlap, one cell for a point, then the large list.

**Tech Stack:** C++20, the Oly ECS and `app::Engine`, `shapes2d`, doctest, Google Benchmark, `./spur` (Docker).

**Spec:** `docs/superpowers/specs/2026-12-14-physics2d-spatial-queries-design.md`

## Global Constraints

- Toolchain only through `./spur` from Git Bash; no compiler on the host.
- `engine/` never depends on `plugins/`; `physics2d` includes only public headers of `ecs`, `app`, `essentials2d`, `shapes2d`; no game names in `plugins/`.
- No public name contains "query" (the glossary's ECS query): `ColliderIndex`, `raycast`, `overlapping`, `containing`.
- Filter is one-sided: a collider is seen when `(collider.layer & mask) != 0`.
- Ray direction of unit length, `maxDistance` finite and `>= 0`; a hit has `0 <= distance <= maxDistance`; an origin inside or on the boundary of a shape does not hit it; a tangent ray hits.
- Raycast ties resolve to the lower entity key `(uint64_t(index) << 32) | generation` (`entityKey` in `collider_set.hpp`).
- Every `ColliderIndex` method is `const`, allocates nothing beyond the caller's vector, locks nothing and writes no shared state. The methods append and never clear.
- No second index; no BVH; no query in TypeScript; the Enxame is not touched.
- Code style: `docs/reference/contributor/code-style.md` and the `code-style` skill (blank lines separate steps, comments only for the why). `./spur format <files>` before each commit.
- New tests with the `add-test-case` skill. Public API changes update `docs/` and `CHANGELOG.md` `## Unreleased` following `docs/reference/contributor/docs-style.md`.
- Run one suite with `./spur test -R '^physics2d\.'` or `./spur test -R '^shapes2d\.'` (debug-asan preset).

## Review Focus

1. A horizontal ray that runs exactly along a grid line (`y = k * cellSize`) between colliders above and below it: hits the nearest one that touches the line. Test in Task 4.
2. A ray with a huge `maxDistance` (`1e30f`) or a query shape far outside the scene (`x = 1e12`): the walk is clipped to the binned AABB, ends at once, no `int32_t` overflow, and still finds a large collider that covers that place. Tests in Tasks 3 and 4.
3. A ray in each of the four directions (negative steps of the DDA) across many cells: same nearest hit as a brute-force scan. Test in Task 5 (random directions against brute force at three cell sizes).
4. A non-finite query (NaN origin, NaN point, a shape with non-finite bounds) or a direction of length 0: an `OLY_ASSERT`, not a silent empty answer or an endless walk. Death cases in Tasks 1, 2, 3 and 4.
5. An entity destroyed after `Collision` and before the query: it is still in the answer, as the docs say; the index is empty before the first `Collision`. Tests in Task 2.

---

### Task 1: `shapes2d` rays

**Files:**
- Modify: `plugins/shapes2d/shapes2d.oly`
- Modify: `plugins/shapes2d/native/include/oly/shapes2d/geometry.hpp`
- Create: `plugins/shapes2d/native/tests/raycast.cpp`
- Modify: `plugins/shapes2d/native/tests/contract_death.cpp`, `plugins/shapes2d/native/tests/CMakeLists.txt`
- Modify: `docs/reference/plugins/shapes2d.md`, `docs/reference/glossary.md` (the Shapes table), `CHANGELOG.md`

**Interfaces:**
- Produces (schema, `oly/shapes2d/schema.generated.hpp`):
  ```
  struct Ray { originX: f32, originY: f32, directionX: f32, directionY: f32 }
  struct RayHit { distance: f32, normalX: f32, normalY: f32 }
  ```
- Produces (`geometry.hpp`, namespace `oly::shapes2d`):
  ```cpp
  std::optional<RayHit> raycast(const Ray& ray, float maxDistance, const WorldCircle& circle);
  std::optional<RayHit> raycast(const Ray& ray, float maxDistance, const Aabb& box);
  std::optional<RayHit> raycast(const Ray& ray, float maxDistance, const Obb& box);
  std::optional<RayHit> raycast(const Ray& ray, float maxDistance, const WorldCapsule& capsule);
  ```

- [ ] **Step 1: Write the failing tests** (`tests/raycast.cpp`, registered as `oly_add_test(MODULE shapes2d NAME raycast SOURCES raycast.cpp)`)

A helper `checkHit(std::optional<RayHit>, distance, normalX, normalY)` checks `has_value()` and each field with `doctest::Approx`. `D = std::numbers::sqrt2_v<float> / 2`.

| Test case | Shape | Ray (origin; direction), maxDistance | Expected |
|---|---|---|---|
| `raycast hits a circle from each side` | `WorldCircle{0, 0, 1}` | `(-5,0;1,0)`, `(5,0;-1,0)`, `(0,-5;0,1)`, `(0,5;0,-1)`, 10 | distance 4, normals `(-1,0)`, `(1,0)`, `(0,-1)`, `(0,1)` |
| `raycast misses, grazes and stops at maxDistance on a circle` | same | `(-5,2;1,0)`; `(-5,1;1,0)`; `(-5,0;1,0)` at 4 and at 3.99; `(-5,0;-1,0)` | none; 5 with `(0,1)`; 4; none; none |
| `a ray from inside or on the boundary does not hit` | circle, `Aabb{-1,-1,1,1}`, `Obb{0,0,1,1,1,0}`, `WorldCapsule{-2,0,2,0,1}` | `(0,0;1,0)` and, per shape, a boundary point with the direction into the shape | none |
| `raycast on a zero-radius circle and a zero-length capsule` | `WorldCircle{0,0,0}`; `WorldCapsule{0,0,0,0,1}` | `(-5,0;1,0)`, 10 | 5 with `(-1,0)`; 4 with `(-1,0)` |
| `raycast hits an aabb from each side, along an edge and at a corner` | `Aabb{-1,-1,1,1}` | the four sides as for the circle; `(-5,1;1,0)`; `(-3,-3;D,D)` | 4 each with the side's normal; 4 with `(-1,0)`; `2·√2` with `(-1,0)` (a corner picks the x axis) |
| `raycast hits a rotated obb` | `Obb{0,0,2,1,0,1}` (90°); `Obb{0,0,1,1,D,D}` (45°) | `(-5,0;1,0)` and `(0,5;0,-1)`; `(-5,-5;D,D)` | 4 with `(-1,0)` and 3 with `(0,1)`; `5·√2 − 1` with `(-D,-D)` |
| `raycast hits a capsule on its side and on its end circles` | `WorldCapsule{-2,0,2,0,1}`; `WorldCapsule{0,-2,0,2,1}` | `(0,5;0,-1)`; `(5,0;-1,0)`; `(5,0.5;-1,0)`; `(2,5;0,-1)`; `(0,5;1,0)`; second capsule `(5,0;-1,0)` | 4 `(0,1)`; 2 `(1,0)`; `3 − √0.75` `(√0.75,0.5)`; 4 `(0,1)` (the end of the side is the circle's top, not an end face); none; 4 `(1,0)` |

Death cases (in `contract_death.cpp`, added to `CASES`): `raycast_direction_not_unit` (`Ray{0,0,2,0}`), `raycast_max_distance_negative` (`-1`), `raycast_max_distance_not_finite` (`INFINITY`), each on a `WorldCircle`, required substrings `{"raycast", "shapes2d::Ray", "direction"}` and `{"raycast", "maxDistance"}`.

- [ ] **Step 2: Run to see them fail**

Run: `./spur test -R '^shapes2d\.'`
Expected: build FAIL, `Ray` and `raycast` not declared.

- [ ] **Step 3: Add the schema structs and the four overloads**

Rules every overload follows, in this order:
1. `OLY_ASSERT(std::abs(lengthSquared - 1.0f) <= 1.0e-4f, "raycast: shapes2d::Ray direction length=%g is not 1", ...)` and `OLY_ASSERT(std::isfinite(maxDistance) && maxDistance >= 0.0f, "raycast: maxDistance=%g must be finite and >= 0", ...)`. The tolerance 1e-4 on the squared length accepts any vector normalized in `float` and rejects a forgotten normalization.
2. `if (contains(shape, ray.originX, ray.originY)) return std::nullopt;` — the closed-set `contains` already defines "inside or on the boundary".
3. The exact test; a hit only when `distance <= maxDistance`.

Methods:
- **Circle:** `m = origin − center`, `b = dot(m, d)`, `c = dot(m, m) − r²`; miss when `b > 0` or `b² − c < 0`; `t = −b − sqrt(b² − c)`. Normal `(hit − center) / r`; when `r == 0` the normal is `−direction` (a zero radius has no normal to divide out).
- **AABB:** slabs in `detail::raycastSlabs(originX, originY, directionX, directionY, Aabb)` returning the entry distance and the entry axis; an axis with direction 0 is a miss when the origin is outside its slab, else unbounded (no division by zero). Equal entry distances pick the x axis. Normal: the entry axis, sign opposite the direction on it.
- **OBB:** origin through `detail::toObbLocal`, direction rotated by `(dx·cos + dy·sin, −dx·sin + dy·cos)`, then `detail::raycastSlabs` against `Aabb{−hw, −hh, hw, hh}`; the normal rotates back by `(nx·cos − ny·sin, nx·sin + ny·cos)`. The overloads share `detail::` helpers that do not assert again.
- **Capsule:** the nearest of the two end circles (`WorldCircle{start, r}`, `WorldCircle{end, r}`) and, when the segment has length > 0, the `Obb` between them (center the midpoint, `halfWidth` half the length, `halfHeight` r, cos/sin of the axis). Take the box hit only when it enters through a long side: a hit through an end face lies inside an end circle, which gives the right normal at the same or a smaller distance.

- [ ] **Step 4: Run the tests**

Run: `./spur test -R '^shapes2d\.'`
Expected: PASS, the three new death cases included.

- [ ] **Step 5: Docs**

- `shapes2d.md`: `Ray` and `RayHit` under `## Shapes`; a section `### Raycast` after `### Overlap` with the four signatures and the rules of Step 3 (unit direction, `maxDistance`, the hit point is `origin + direction × distance`, the outward unit normal, the origin-inside rule and why: a shooter does not hit its own collider; use `contains` to ask "inside?"; tangent hits; exact, no iteration). `## In TypeScript`: `Ray` and `RayHit` are generated types, `raycast` is C++ only.
- Glossary, Shapes table: "ray: an origin and a unit direction" (`Ray`), "raycast: the first point where a ray meets a shape's boundary within a maximum distance" (`raycast`, `RayHit`).
- `CHANGELOG.md`, `## Unreleased`, `### Added`: `shapes2d::Ray`, `RayHit` and `raycast`, linking to `docs/reference/plugins/shapes2d.md#raycast`.

- [ ] **Step 6: Commit**

```bash
./spur format plugins/shapes2d/native/include/oly/shapes2d/geometry.hpp plugins/shapes2d/native/tests/raycast.cpp plugins/shapes2d/native/tests/contract_death.cpp
git add plugins/shapes2d docs CHANGELOG.md
git commit -m "feat(shapes2d): exact raycast against each world shape"
```

---

### Task 2: `ColliderIndex` owns the grid, and the point query

**Files:**
- Modify: `plugins/physics2d/native/include/oly/physics2d/plugin.hpp`
- Create: `plugins/physics2d/native/src/collider_index.hpp`, `plugins/physics2d/native/src/collider_index.cpp`
- Modify: `plugins/physics2d/native/src/broadphase.hpp`, `broadphase.cpp`, `detection.hpp`, `plugin.cpp`
- Modify: `plugins/physics2d/native/tests/support/collision_fixture.hpp`
- Create: `plugins/physics2d/native/tests/collider_index.cpp`
- Modify: `plugins/physics2d/native/tests/CMakeLists.txt`, `plugins/physics2d/native/tests/contract_death.cpp`

**Interfaces:**
- Consumes: `shapes2d::contains`, `shapes2d::bounds` (existing).
- Produces (`plugin.hpp`):
  ```cpp
  struct RaycastHit {
    ecs::Entity entity;
    float distance;
    float normalX;
    float normalY;
  };

  namespace detail {
    struct ColliderIndexState;
    class ColliderIndexAccess;
  }

  class ColliderIndex {
   private:
    friend class detail::ColliderIndexAccess;

    std::unique_ptr<detail::ColliderIndexState> state_;

   public:
    ColliderIndex();
    ColliderIndex(ColliderIndex&&) noexcept;
    ColliderIndex& operator=(ColliderIndex&&) noexcept;
    ~ColliderIndex();

    std::optional<RaycastHit> raycast(const shapes2d::Ray& ray, float maxDistance, uint32_t mask) const;
    void overlapping(const shapes2d::WorldCircle& shape, uint32_t mask, std::vector<ecs::Entity>& out) const;
    void overlapping(const shapes2d::Aabb& shape, uint32_t mask, std::vector<ecs::Entity>& out) const;
    void overlapping(const shapes2d::Obb& shape, uint32_t mask, std::vector<ecs::Entity>& out) const;
    void overlapping(const shapes2d::WorldCapsule& shape, uint32_t mask, std::vector<ecs::Entity>& out) const;
    void containing(float x, float y, uint32_t mask, std::vector<ecs::Entity>& out) const;
  };
  ```
  This task declares all five methods; `raycast` and `overlapping` are defined in Tasks 3 and 4. Until then, define them with `OLY_ASSERT(false, "ColliderIndex::<method>: not built yet")` so the target links; Tasks 3 and 4 replace those bodies.
- Produces (`src/collider_index.hpp`): `struct detail::ColliderIndexState { ColliderSet colliders; UniformGrid grid; };` and `detail::ColliderIndexAccess::state(ColliderIndex&) -> ColliderIndexState&`, `state(const ColliderIndex&) -> const ColliderIndexState&`.
- Produces (`UniformGrid`, all `const`, used by Tasks 3 and 4):
  ```cpp
  struct CellRange {
    int32_t minX;
    int32_t minY;
    int32_t maxX;
    int32_t maxY;
  };

  double cellSize() const noexcept;
  int32_t cellOf(float coordinate) const noexcept;  // the same floor(coordinate / cellSize) the binning and the report cell use
  std::optional<CellRange> cellsCovering(const shapes2d::Aabb& box) const;  // box clipped to the binned AABB; nullopt when outside or nothing is binned
  std::optional<shapes2d::Aabb> binnedBounds() const noexcept;  // nullopt when nothing is binned
  uint32_t binnedEntryCount() const noexcept;
  std::span<const uint32_t> largeColliders() const noexcept;
  template <class Visit> void forEachInCell(int32_t cellX, int32_t cellY, Visit&& visit) const;  // visit(uint32_t collider)
  ```

- [ ] **Step 1: Write the failing tests** (`tests/collider_index.cpp`, `oly_add_test(MODULE physics2d NAME collider_index SOURCES collider_index.cpp SUPPORT engine/runtime/ecs/tests/support)`)

Fixture additions: `const oly::physics2d::ColliderIndex& index()` returning `world.resource<oly::physics2d::ColliderIndex>()`; a test helper `sortedByKey(std::vector<Entity>)`.

```cpp
TEST_CASE("the index is empty before the first Collision") {
  // spawn a circle at (0,0) r 1, no step: containing(0, 0, UINT32_MAX, out) leaves out empty.
}

TEST_CASE("containing finds the colliders that contain a point") {
  // cellSize 2; boxes centered (1,1) and (3,1), half extents 1; a circle at (10,10) r 1; one step.
  // containing(1, 1) == {first box}; containing(2, 1) == {both boxes} (shared edge, closed sets);
  // containing(10, 10) == {circle}; containing(50, 50) is empty.
}

TEST_CASE("containing filters by layer and appends without clearing") {
  // boxes at the same place with Collider{1, UINT32_MAX} and Collider{2, UINT32_MAX};
  // containing(..., mask 2) == {second}; calling again with mask 1 on the same out gives {second, first}.
}

TEST_CASE("containing sees a large collider") {
  // cellSize 1; a box of half extents 100 (more than MaxCellsPerCollider cells); containing(90, 90) == {box}.
}

TEST_CASE("a system in UpdateAfter sees this step's position, one in Update the previous step's") {
  // a circle r 1 at (0,0) with Body{60, 0} (moves 1 per step at 60 Hz); a test system in Update and one in UpdateAfter
  // call containing(2.5, 0) and containing(1.5, 0) and store what they found. In step 2:
  // UpdateAfter finds the circle at 2.5 (x = 2, this step); Update does not find it at 2.5 but finds it at 1.5
  // (x = 1, step 1's Collision), so its index is the previous one, not an empty one.
}

TEST_CASE("queries use the cell size the grid was built with") {
  // cellSize 32, a circle at (100,100) r 1, one step; a system in Update sets cellSize = 1 and then calls containing(100, 100):
  // it finds the circle.
}

TEST_CASE("an entity destroyed after Collision is still in the answer") {
  // one step, destroy the circle, containing at its center still returns its Entity, and world.alive(entity) is false.
}
```

Death case (`contract_death.cpp`): `index_containing_point_not_finite` — after one step, `containing(NAN, 0, UINT32_MAX, out)`, required `{"ColliderIndex::containing", "not finite"}`.

- [ ] **Step 2: Run to see them fail**

Run: `./spur test -R '^physics2d\.'`
Expected: build FAIL, `ColliderIndex` not declared.

- [ ] **Step 3: Move the grid into `ColliderIndex`**

- `DetectionScratch` keeps only `candidates` and `touching`. `detectContacts` takes `app::Res<ColliderIndex> index` and gathers into `detail::ColliderIndexAccess::state(*index).colliders`, then runs `findCandidates` and `collectTouching` on that state. `Plugin::install` inserts `ColliderIndex{}`; the plugin comment names it among the resources.
- `UniformGrid::findCandidates` stores `cellSize_` (the `double` it bins with) and, in `collectEntries`, the AABB of the binned colliders (`hasBinned_` plus four floats). `collectEntries` and `reportGridPairs` call `cellOf` so the queries and the pair finder share one floor rule.
- `forEachInCell`: hash the cell with `bucketOf` and the stored bucket mask, visit each entry of that bucket whose `(cellX, cellY)` matches. On a grid never built, `bucketStarts_` is empty: visit nothing.
- `cellsCovering`: intersect the box with the binned AABB (inclusive), then `cellOf` each corner. Clipping first keeps every cell coordinate inside the range the binning accepted, so a query far away never overflows `int32_t`.
- `ColliderIndex` constructor allocates the state once; the move operations and the destructor are `= default` in `collider_index.cpp`, where `ColliderIndexState` is complete.

- [ ] **Step 4: Implement `containing`**

`OLY_ASSERT(std::isfinite(x) && std::isfinite(y), "ColliderIndex::containing: point x=%g y=%g is not finite", ...)`. If `cellsCovering(Aabb{x, y, x, y})` gives a cell, `forEachInCell` on it: mask, then `shapes2d::contains` on the collider's world shape picked by a `switch` on `colliders.kinds[collider]`. Then every collider of `largeColliders()`: mask, `contains`. One cell holds each collider once, so no dedupe. Put the `switch` in one helper `shapeOf(colliders, collider, visit)` (visit receives the world shape) in `collider_index.cpp`; Tasks 3 and 4 reuse it.

- [ ] **Step 5: Run the tests**

Run: `./spur test -R '^physics2d\.'`
Expected: PASS, the existing contacts, events and determinism suites included (the move changes no contact).

- [ ] **Step 6: Commit**

```bash
./spur format plugins/physics2d/native/include/oly/physics2d/plugin.hpp plugins/physics2d/native/src/*.hpp plugins/physics2d/native/src/*.cpp plugins/physics2d/native/tests/*.cpp plugins/physics2d/native/tests/support/*.hpp
git add plugins/physics2d
git commit -m "feat(physics2d): ColliderIndex resource and the point query"
```

---

### Task 3: `overlapping`

**Files:**
- Modify: `plugins/physics2d/native/src/collider_index.cpp`
- Modify: `plugins/physics2d/native/tests/collider_index.cpp`, `plugins/physics2d/native/tests/contract_death.cpp`, `plugins/physics2d/native/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 2's `UniformGrid` accessors and `shapeOf`; `shapes2d::bounds`, `shapes2d::overlaps` for the 12 pairs (query shape × collider `WorldCircle`/`Obb`/`WorldCapsule`, all exist).
- Produces: the four `ColliderIndex::overlapping` overloads.

- [ ] **Step 1: Write the failing tests** (in `tests/collider_index.cpp`, `cellSize = 4` unless said)

```cpp
TEST_CASE("overlapping finds the colliders that overlap each query shape") {
  // circles r 1 at (0,0), (10,0), (20,0); one step; results sorted by key:
  // WorldCircle{10, 0, 0.5} -> {middle}; Aabb{9, -1, 21, 1} -> {middle, right};
  // Obb{5, 0, 6, 0.5, 1, 0} -> {left, middle}; WorldCapsule{0, 0, 20, 0, 0.1} -> {all three}.
}

TEST_CASE("a collider that spans many cells comes out once") {
  // a box of half extents 10 at (0,0) (36 cells); overlapping(Aabb{-20, -20, 20, 20}) has size 1.
}

TEST_CASE("an overlap that covers more cells than the grid has entries scans the colliders") {
  // the three circles; overlapping(Aabb{-4000, -4000, 4000, 4000}) == {all three}, each once.
}

TEST_CASE("overlapping filters by layer and sees a large collider") {
  // mask: as for containing. Large: cellSize 1, a box of half extents 100 at (0,0) plus a circle at (50, 50);
  // overlapping(WorldCircle{50, 50, 1}) == {box, circle}.
}

TEST_CASE("an overlap far outside the scene does not walk the grid") {
  // the three circles; overlapping(Aabb{1e12, 1e12, 1e12 + 1, 1e12 + 1}) is empty, no assert, no hang.
}
```

Death case: `index_overlapping_shape_not_finite` — `overlapping(WorldCircle{NAN, 0, 1}, ...)`, required `{"ColliderIndex::overlapping", "not finite"}`.

- [ ] **Step 2: Run to see them fail**

Run: `./spur test -R '^physics2d\.collider_index'`
Expected: FAIL on the `not built yet` assert.

- [ ] **Step 3: Implement the four overloads through one template in `collider_index.cpp`**

```cpp
template <class Shape>
void appendOverlapping(const ColliderIndexState& state, const Shape& shape, uint32_t mask, std::vector<ecs::Entity>& out);
```

1. `bounds = shapes2d::bounds(shape)`; `OLY_ASSERT` the four bounds finite (`"ColliderIndex::overlapping: the bounds of the shape are not finite"`).
2. `cellsCovering(bounds)`. If it gives a range whose cell count (computed in `uint64_t`) is greater than `binnedEntryCount()`, scan every collider of the `ColliderSet` in index order (mask, AABB, exact) and return: this includes the large ones, so skip step 4. This bound is the spec's §5.4 rule: the cost is the smaller of the cells and the entries.
3. Else walk the cells, `cellY` outer, `cellX` inner. For each entry: mask; AABB overlap; report only when `cellOf(max(bounds.minX, colliderMinX)) == cellX && cellOf(max(bounds.minY, colliderMinY)) == cellY` (the pair finder's rule: the cell of the minimum corner of the intersection is covered by both, and by no other cell); then `shapes2d::overlaps(shape, colliderShape)`.
4. Every collider of `largeColliders()`: mask, AABB, exact.

- [ ] **Step 4: Run the tests**

Run: `./spur test -R '^physics2d\.'`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
./spur format plugins/physics2d/native/src/collider_index.cpp plugins/physics2d/native/tests/*.cpp
git add plugins/physics2d
git commit -m "feat(physics2d): find the colliders that overlap a world shape"
```

---

### Task 4: `raycast`

**Files:**
- Modify: `plugins/physics2d/native/src/collider_index.cpp`
- Modify: `plugins/physics2d/native/tests/collider_index.cpp`, `plugins/physics2d/native/tests/contract_death.cpp`, `plugins/physics2d/native/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 1's `shapes2d::raycast`; Task 2's grid accessors and `shapeOf`; `entityKey`.
- Produces: `ColliderIndex::raycast`.

- [ ] **Step 1: Write the failing tests** (`cellSize = 4` unless said; ray `(origin; direction)`, `maxDistance` 100, mask `UINT32_MAX`)

```cpp
TEST_CASE("raycast returns the nearest collider") {
  // circles r 1 at (10,0), (20,0), (30,0); ray (0,0; 1,0): entity at 10, distance 9, normal (-1, 0).
  // ray (40,0; -1,0): entity at 30, distance 9, normal (1, 0).
  // ray (10,-40; 0,1): entity at 10, distance 39, normal (0, -1).
}

TEST_CASE("raycast skips a collider the mask does not see") {
  // circle at 10 with Collider{2, UINT32_MAX}, at 20 with Collider{1, UINT32_MAX}; mask 1 -> the one at 20.
}

TEST_CASE("raycast hits a collider in many cells and a large collider") {
  // box half extents 10 at (50,0): ray (0,0; 1,0) -> distance 40.
  // cellSize 1, box half extents 100 at (300,0) and a circle at (150,0): ray (0,0; 1,0) -> the circle, distance 149;
  // remove the circle: the box, distance 200.
}

TEST_CASE("a ray that starts inside a collider passes it") {
  // circle r 2 at (0,0), circle r 1 at (10,0); ray (0,0; 1,0) -> the second, distance 9.
}

TEST_CASE("a ray in empty space hits nothing, even a very long one") {
  // the three circles; ray (0, 1000; 1,0) at maxDistance 1e30f -> nullopt.
}

TEST_CASE("a ray along a grid line hits the colliders that touch it") {
  // cellSize 4; box center (10, 5) half extents 1 (touches y = 4 from above), box center (20, 3) half extents 1 (touches from below);
  // ray (0, 4; 1, 0) -> the first box, distance 9; ray (15, 4; 1, 0) -> the second, distance 4.
}

TEST_CASE("two hits at the same distance resolve to the lower entity key") {
  // circles r 1 at (10, 0.5) and (10, -0.5), spawned in this order; ray (0,0; 1,0) -> the one with the lower key.
}

TEST_CASE("a tie at the exit of a cell is resolved in the next cell") {
  // cellSize 4. First spawn B = box center (5, 2) half extents 1: its hit at x = 4 lies only in cell 1.
  // Then A = circle center (4, 3) r 1: the ray grazes it at (4, 2), found from cell 0.
  // ray (0.5, 2; 1, 0): both at distance 3.5; expected B (lower key). A stop test that is not strict returns A.
}
```

Death cases: `index_raycast_direction_not_unit` (`Ray{0,0,0,0}`, required `{"ColliderIndex::raycast", "direction"}`) and `index_raycast_origin_not_finite` (`Ray{NAN,0,1,0}`, required `{"ColliderIndex::raycast", "not finite"}`).

- [ ] **Step 2: Run to see them fail**

Run: `./spur test -R '^physics2d\.collider_index'`
Expected: FAIL on the `not built yet` assert.

- [ ] **Step 3: Implement `raycast`**

1. Assert the direction (same 1e-4 tolerance as `shapes2d`), `maxDistance` finite and `>= 0`, origin finite; messages start with `ColliderIndex::raycast:`.
2. `consider(collider, limit)`: mask; the ray against the collider's AABB by slabs, accepting an origin inside it (the AABB holds more than the shape); then `shapes2d::raycast(ray, limit, shape)` through `shapeOf`. Keep the hit if it is nearer than the best, or at the same distance with a lower `entityKey`. Pass `limit = best ? best->distance : maxDistance`: a farther hit cannot win and an equal one still comes back for the tie rule.
3. Clip the ray to `binnedBounds()` (slabs, origin inside allowed) and to `maxDistance`: `[tStart, tEnd]`. Empty, or nothing binned: skip to 5. This bounds the walk for any `maxDistance`.
4. DDA (Amanatides–Woo) in `double`, from the cell of `origin + direction × tStart`, clamped to `cellsCovering(binnedBounds)`. Per cell: `forEachInCell` → `consider`. `cellExit = min(tMaxX, tMaxY)`. Stop when `best && best->distance < cellExit` (strict, so a tie at the exit is still met in the next cell) or when `cellExit > tEnd`. Step the axis with the smaller `tMax`; on equal values step x only (the next iteration steps y, visiting the cell in between, which costs one empty lookup and never skips the cell that holds the corner). An axis with direction 0 has `tMax = tDelta = +infinity`.
5. Every collider of `largeColliders()`: `consider`.
6. Return `RaycastHit{colliders.entities[best], distance, normalX, normalY}`.

- [ ] **Step 4: Run the tests**

Run: `./spur test -R '^physics2d\.'`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
./spur format plugins/physics2d/native/src/collider_index.cpp plugins/physics2d/native/tests/*.cpp
git add plugins/physics2d
git commit -m "feat(physics2d): raycast against the colliders through the grid"
```

---

### Task 5: Queries agree with brute force, on any thread count, without allocating

**Files:**
- Modify: `plugins/physics2d/native/tests/determinism.cpp`
- Modify (only if a test fails): `plugins/physics2d/native/src/*`

**Interfaces:**
- Consumes: the existing `makeScene`, `spawnSpec`, `poseAll`, `Posed`, `fold`, `allocationCount()` of `determinism.cpp`; `ColliderIndex`.

- [ ] **Step 1: Write the tests**

The probes: 2000 from `std::mt19937(11)` with integer draws as `makeScene` does: an origin in the 400×400 scene, a direction `(cos a, sin a)` with `a` from 0 to 2π (all four quadrants of the DDA), `maxDistance` in `[0, 200]`, an overlap shape cycling over the four kinds with sizes 1–10, and a point.

```cpp
TEST_CASE("queries equal a brute-force scan at every cell size") {
  // for cellSize in {0.5, 4, 32, 1000}: spawn the static scene, one step; for each probe:
  // raycast == the nearest of shapes2d::raycast over poseAll (ties by key), entity and distance equal;
  // sortedByKey(overlapping(...)) == every posed collider that shapes2d::overlaps the probe shape, by key;
  // sortedByKey(containing(...)) == every posed collider that shapes2d::contains the point.
  // CHECK at least one raycast hit, one non-empty overlap and one non-empty containing.
}

TEST_CASE("queries do not depend on the thread count") {
  // for 1 and 8 threads: the moving scene, 10 steps; a test system in UpdateAfter runs every probe through
  // Query<const Probe>::eachParallel<ProbeResult> (Probe holds the probe's index), with Res<const ColliderIndex>.
  // ProbeResult (trivially copyable): the hit's key and bit_cast distance, a fold of the overlap list and of the containing list,
  // in append order. Fold the outputs in block order into one hash per run; CHECK(hashOn8 == hashOn1).
}

TEST_CASE("warm queries inside eachParallel allocate nothing") {
  // for 1 and 8 threads: the static scene; a resource ProbeBuffers holds one std::vector<Entity> per probe, reserved to 256.
  // The UpdateAfter system clears and fills buffers[probe] with overlapping and containing, and raycasts, inside eachParallel.
  // A system in Update records allocationCount() and one ordered after the query system stores the difference;
  // 10 warm steps, then CHECK every difference of 10 more == 0.
}
```

The per-probe buffer, not a `thread_local` one, keeps the warm-up deterministic: which pool thread runs a block changes per step.

- [ ] **Step 2: Run**

Run: `./spur test -R '^physics2d\.determinism'`
Expected: PASS. A failure is a defect of Tasks 2–4: fix it in `src/` (typical causes: the DDA skips a cell for a negative direction, the report cell uses a floor other than `cellOf`, a tie compares keys only within one cell), then rerun.

- [ ] **Step 3: Run under ThreadSanitizer**

Run: `./spur tsan-test -R '^physics2d\.'`
Expected: PASS, no report.

- [ ] **Step 4: Commit**

```bash
./spur format plugins/physics2d/native/tests/determinism.cpp
git add plugins/physics2d
git commit -m "test(physics2d): queries match brute force and are deterministic"
```

---

### Task 6: Benchmark

**Files:**
- Create: `plugins/physics2d/native/bench/queries.cpp`
- Modify: `plugins/physics2d/native/bench/CMakeLists.txt` (`oly_add_bench(MODULE physics2d NAME queries SOURCES queries.cpp)`)
- Create: `docs/reference/benchmarks/physics2d/queries.json`
- Modify: `docs/reference/benchmarks/physics2d/README.md` (a `## Queries` section), `docs/how-to/contributor/run-benchmarks.md` (the list of executables)

**Interfaces:**
- Consumes: the `Scene` and `latticePositions` pattern of `bench/contacts.cpp` (copy into the new file; the two benchmarks are separate executables).

- [ ] **Step 1: Write the benchmarks**

Scene: 100 000 circles r 2 on the lattice of `contacts.cpp` (spacing 3, jitter ±1.5, seed 7), `ColliderSettings::cellSize = 4` (about a collider's size; the record says it). 10 000 probe entities, each with a plain `Probe` component (origin, direction, shape) from `std::mt19937(11)`. A system in `UpdateAfter` runs the probes through `eachParallel`, with a mode in a resource. Threads ∈ {1, 0} (0 is every core).

- `BM_StepWithoutQueries/threads`: mode off; the baseline.
- `BM_StepWithRaycasts/threads`: rays of `maxDistance` 12 (three cells).
- `BM_StepWithOverlaps/threads`: `WorldCircle` r 2 at the probe origin.
- `BM_LongRaycasts`: 1 thread, 1000 rays across the whole scene (`maxDistance` the scene's diagonal), straight on the resource outside the engine.
- `BM_WideOverlaps`: 1 thread, 1000 `Aabb` of 40×40 (10×10 cells), on the resource.
- `BM_BruteForceRaycasts/N` and `BM_BruteForceOverlaps/N`: N = 10 000 posed circles in a vector, 1000 queries each by a loop over all of them.
- Counter `per_query` (iteration-invariant rate, inverted) on each.

- [ ] **Step 2: Build and run in release**

```bash
PRESET=release ./spur build
./spur dev ./build/release/bench/physics2d_bench_queries --benchmark_repetitions=5 --benchmark_report_aggregates_only=true --benchmark_out=docs/reference/benchmarks/physics2d/queries.json
```

Expected: the JSON file exists with every benchmark's aggregates.

- [ ] **Step 3: Write the record**

A `## Queries` section in `docs/reference/benchmarks/physics2d/README.md`, in the form of its `## Method` and tables: commit, command, machine; per-query cost = (with − without) / 10 000 for raycasts and overlaps on 1 and all threads; long rays and wide overlaps per query; brute force per query at N = 10 000 and the speedup, saying it was measured at the smaller N. No pass target. If the long ray is slower than the brute force at 10 000, say so: it is the condition of the spec's §4 for a BVH.

- [ ] **Step 4: Commit**

```bash
./spur format plugins/physics2d/native/bench/queries.cpp
git add plugins/physics2d/native/bench docs/reference/benchmarks docs/how-to/contributor/run-benchmarks.md
git commit -m "bench(physics2d): cost of raycasts and overlaps against brute force"
```

---

### Task 7: `physics2d` reference docs, glossary, changelog

**Files:**
- Modify: `docs/reference/plugins/physics2d.md`, `docs/reference/plugins/README.md` (the `physics2d` row)
- Modify: `docs/explanation/architecture/plugins.md` (the `## physics2d` paragraph)
- Modify: `docs/reference/glossary.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: every public name of Tasks 2–4 and the numbers of Task 6.

- [ ] **Step 1: `physics2d.md`**

Under `## Resources`, a `### ColliderIndex` section after `### Contacts`: C++ only; a table of the five methods; `RaycastHit`; the one-sided filter and `UINT32_MAX`; the caller owns the vector, the methods append and never clear; the append order is unspecified but the same on any thread count, sort if you need an order; ties by the lower entity key; the origin-inside rule (link to `shapes2d.md#raycast`); when it answers (this step from `UpdateAfter`, the previous step in `Update` and `Physics`, empty before the first `Collision`, an entity in an answer may be dead); thread-safe through `Res<const ColliderIndex>`, for use in `eachParallel`. A short example: a system in `UpdateAfter` with `app::Res<const oly::physics2d::ColliderIndex>` that raycasts. Under `## Limits`: no shape cast, no "all hits", only entities with a `Collider`, a long ray walks every cell it crosses (link to the benchmark). `## In TypeScript`: `ColliderIndex` is not visible.

- [ ] **Step 2: Glossary rows**

In the `physics2d` table: "collider index: the read-only view of the colliders of the last `Collision`, which answers raycast, overlap and point questions" (`oly::physics2d::ColliderIndex`, `RaycastHit`; C++ only).

- [ ] **Step 3: `CHANGELOG.md`, `## Unreleased`, `### Added`**

`physics2d::ColliderIndex` (`raycast`, `overlapping`, `containing`) and `RaycastHit`, linking to `docs/reference/plugins/physics2d.md#colliderindex`. No breaking entry: `DetectionScratch` was private.

- [ ] **Step 4: Check the whole build**

```bash
./spur test
./spur native-games-test
./spur ts
```

Expected: all PASS; `./spur ts` generates `Ray` and `RayHit` in the `shapes2d` TypeScript types.

- [ ] **Step 5: Commit**

```bash
git add docs CHANGELOG.md
git commit -m "docs(physics2d): raycast and spatial queries"
```
