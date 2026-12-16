# physics2d solid bodies Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Solid colliders stop passing through each other: after detection, in the same step, `physics2d` separates them and removes the velocity that drives them together.

**Architecture:** `shapes2d` gains `penetration` (depth and normal) for the six shape pairs. `essentials2d` gains `propagateFrom(world, roots)`, which recomputes the `WorldTransform` of given roots and their descendants at once. In `Collision`, after `detectContacts`, `physics2d.resolveContacts` runs 4 serial passes over the touching pairs and writes `Position` and `Body`; then the exclusive system `physics2d.propagateCorrected` calls `propagateFrom` with the corrected bodies.

**Tech Stack:** C++20, the Oly ECS and `app::Engine`, `shapes2d`, `essentials2d`, doctest, Google Benchmark, `./spur` (Docker).

**Spec:** `docs/superpowers/specs/2026-12-15-physics2d-solid-bodies-design.md`

## Global Constraints

- Toolchain only through `./spur` from Git Bash; no compiler on the host.
- Run only the touched plugins' suites: `./spur test -R '^(shapes2d|essentials2d|physics2d)\.'`, narrowed per task. Never the full `./spur test` nor `./spur native-games-test`.
- `engine/` never depends on `plugins/`; `physics2d` includes only public headers of `core`, `ecs`, `app`, `essentials2d`, `shapes2d`; no game names in `plugins/`. `essentials2d` does not learn about `physics2d`.
- `propagateTransforms` stays registered once. No new phase. The Enxame is not touched.
- Passes: 4. `penetrationSlop`: `f32`, default `0.01`, finite and `>= 0` (`OLY_ASSERT` otherwise).
- The response is serial, follows a fixed order, gives the same result on any thread count and allocates nothing in a warm step.
- Only entities whose displacement or velocity changed are written (a mutable `Lookup::get` marks the component even without a write: read through `Lookup<const T>`).
- Code style: `docs/reference/contributor/code-style.md` and the `code-style` skill: blank lines separate steps, never lines; a multi-line scope has a blank line before and after; a comment only for a why the code cannot say. `./spur format <files>` before each commit.
- New tests with the `add-test-case` skill: `CHECK_INVARIANTS(world)` in each case with a `World`. Public API changes update `docs/` and `CHANGELOG.md` `## Unreleased` in the same task, following `docs/reference/contributor/docs-style.md`.

## Known deviation from the spec

Spec §5.5 says a world at rest recomputes nothing. That holds for every entity **without** `Body`. `physics2d.integrate` iterates a mutable `Position`, so it already marks every `Body` as changed in every step, even at velocity zero, and `propagateTransforms` recomputes them. This predates this work. The plan leaves `integrate` as it is, because skipping still bodies needs a lookup by entity in the hot loop of moving ones and that cost is not measured. The change-detection test uses colliders without `Body`, and the docs state the exception.

## Review Focus

1. A body spawned fully inside a thick wall, or two bodies at the same position: it leaves by the shortest side in one step, the bodies separate, and no value is NaN. Task 3.
2. A body squeezed between two walls closer than its width: it stays bounded and finite for many steps, not launched out. Task 4.
3. `Sensor` added to or removed from a resting collider while the game runs (a door that opens): the next step obeys it. Task 3.
4. A world far from the origin (x = 4096): a body still slides over tile seams without losing speed. Task 4.
5. `penetrationSlop = 0`: the body ends touching the wall, with no crash or drift. Task 3.

## Files

| File | Responsibility |
|---|---|
| `plugins/shapes2d/native/include/oly/shapes2d/penetration.hpp` (new) | the six `penetration` overloads; `geometry.hpp` is already 437 lines |
| `plugins/essentials2d/native/src/propagation.cpp` | `propagateFrom`, next to the composition it shares with `propagateTransforms` |
| `plugins/physics2d/native/src/collider_set.hpp` | gains `shapeOf`, moved from `collider_index.cpp` |
| `plugins/physics2d/native/src/detection.hpp`, `narrowphase.*` | touching pairs carry collider indices |
| `plugins/physics2d/native/src/response.hpp`, `response.cpp` (new) | the passes, with no ECS |
| `plugins/physics2d/native/src/plugin.cpp` | the two systems: read roles, call the passes, write back |

---

### Task 1: `shapes2d::penetration`

**Files:**
- Modify: `plugins/shapes2d/shapes2d.oly`
- Create: `plugins/shapes2d/native/include/oly/shapes2d/penetration.hpp`
- Create: `plugins/shapes2d/native/tests/penetration.cpp`; modify `plugins/shapes2d/native/tests/CMakeLists.txt`
- Modify: `docs/reference/plugins/shapes2d.md`, `docs/reference/glossary.md` (Shapes table), `CHANGELOG.md`

**Interfaces:**
- Produces (schema): `struct Penetration { depth: f32, normalX: f32, normalY: f32 }`
- Produces (`oly::shapes2d`, `inline`):
  ```cpp
  std::optional<Penetration> penetration(const WorldCircle& first, const WorldCircle& second);
  std::optional<Penetration> penetration(const WorldCircle& circle, const Obb& box);
  std::optional<Penetration> penetration(const WorldCircle& circle, const WorldCapsule& capsule);
  std::optional<Penetration> penetration(const Obb& first, const Obb& second);
  std::optional<Penetration> penetration(const Obb& box, const WorldCapsule& capsule);
  std::optional<Penetration> penetration(const WorldCapsule& first, const WorldCapsule& second);
  ```
  The unit normal points from the first argument to the second; moving the second by `normal × depth` leaves them touching.

- [ ] **Step 1: Write the failing tests** (`oly_add_test(MODULE shapes2d NAME penetration SOURCES penetration.cpp)`)

`checkPenetration(const std::optional<Penetration>&, float depth, float normalX, float normalY)` checks `has_value()` and each field with `doctest::Approx(...).epsilon(1e-4)`. One `TEST_CASE` per pair. Obb fields are `{centerX, centerY, halfWidth, halfHeight, cosine, sine}`, `D = √2/2`.

| Pair | First | Second | Depth, normal |
|---|---|---|---|
| circle, circle | `{0,0,1}` | `{1.5,0,1}`, `{-1.5,0,1}`, `{0,1.5,1}`, `{0,-1.5,1}` | 0.5 with `(1,0)`, `(-1,0)`, `(0,1)`, `(0,-1)` |
| | `{0,0,1}` | `{2,0,1}`; `{3,0,1}`; `{0,0,1}` | 0 `(1,0)`; none; 2 `(1,0)` |
| | `{0,0,2}` | `{0.25,0,0.5}` (inside) | 2.25 `(1,0)` |
| circle, Obb | `{2.5,0,1}`, `{-2.5,0,1}`, `{0,1.5,1}`, `{0,-1.5,1}` | `{0,0,2,1,1,0}` | 0.5 with `(-1,0)`, `(1,0)`, `(0,-1)`, `(0,1)` |
| | `{2.6,1.8,1.5}` (corner) | same | 0.5 `(-0.6,-0.8)` |
| | `{0,0.5,1}`; `{0,0,1}`; `{3,0,1}`; `{4,0,1}` | same | 1.5 `(0,-1)`; 2 `(0,1)`; 0 `(-1,0)`; none |
| | `{0,2.5,1}` | `{0,0,2,1,0,1}` (90°) | 0.5 `(0,-1)` |
| circle, capsule | `{0,1.5,1}`; `{0,-1.5,1}`; `{3.5,0,1}`; `{-3.5,0,1}` | `{-2,0,2,0,1}` | 0.5 with `(0,-1)`; `(0,1)`; `(-1,0)`; `(1,0)` |
| | `{0,0,1}`; `{0,2,1}`; `{0,3,1}` | same | 2 `(0,1)`; 0 `(0,-1)`; none |
| | `{0,0,1}` | `{0,0,0,0,1}` | 2 `(1,0)` |
| Obb, Obb | `{0,0,1,1,1,0}` | `{±1.5,0,1,1,1,0}`, `{0,±1.5,1,1,1,0}` | 0.5 along the matching signed axis |
| | same | `{2,0,1,1,1,0}`; `{3,0,1,1,1,0}`; `{0,0,1,1,1,0}` | 0 `(1,0)`; none; 2 `(1,0)` |
| | same | `{2,0,1,1,D,D}` (45°) | `√2 − 1` `(1,0)` |
| | `{0,0,4,4,1,0}` | `{3,0,1,1,1,0}` (inside) | 2 `(1,0)` |
| Obb, capsule | `{0,0,1,1,1,0}` | `{-2,1.5,2,1.5,1}`; `{-2,-1.5,2,-1.5,1}`; `{1.5,0,4,0,1}`; `{-4,0,-1.5,0,1}` | 0.5 with `(0,1)`; `(0,-1)`; `(1,0)`; `(-1,0)` |
| | same | `{-3,0,3,0,0.5}` (crosses); `{-2,2,2,2,1}`; `{-2,3,2,3,1}` | 1.5 `(0,1)`; 0 `(0,1)`; none |
| capsule, capsule | `{-2,0,2,0,1}` | `{0,1.5,0,4,1}`; `{0,-4,0,-1.5,1}`; `{3.5,0,6,0,1}`; `{-6,0,-3.5,0,1}` | 0.5 with `(0,1)`; `(0,-1)`; `(1,0)`; `(-1,0)` |
| | `{-2,0,2,0,0.5}` | `{0,-1,0,3,0.5}` (crosses) | 2 `(0,1)` |
| | `{-2,0,2,0,1}` | `{1,0,5,0,1}` (collinear); `{-2,2,2,2,1}`; `{0,3,0,5,1}` | 2 `(0,1)`; 0 `(0,1)`; none |
| | `{0,0,0,0,1}` | `{0,0,0,0,1}` | 2 `(1,0)` |

Two more cases loop over all six pairs with 5000 random shape pairs each, `std::mt19937(13)`, centres in `[-3, 3]`, sizes in `[0.1, 2]`, any angle:
- `penetration agrees with overlaps`: `penetration(a, b).has_value() == overlaps(a, b)`, skipping a pair whose reported depth is below `1e-4`; every field is finite, depth `>= 0`, normal length within `1e-4` of 1.
- `penetration is the shortest way out and leaves the pair touching`, for depth above `1e-2`: after moving the second by `normal × (depth + 1e-3)`, `overlaps` is false; after moving it by `0.99 × depth` along each of 32 evenly spaced directions, `overlaps` is true.

- [ ] **Step 2: Run to see them fail**

Run: `./spur test -R '^shapes2d\.'`
Expected: build FAIL, `oly/shapes2d/penetration.hpp` not found.

- [ ] **Step 3: Implement the struct and the six overloads**

Every shape is a core (a point, a segment or a box) grown by a radius (0 for an `Obb`). Two cases:

1. **Cores apart** (closest distance `d > 0`): the normal is the closest-points vector over `d`, the depth is `radiusSum − d`, and a negative depth is no value. The existing `detail::*DistanceSquared` functions return only the distance, so add variants that return the vector.
2. **Cores touching or crossing** (`d == 0`): separating axes over the cores. Per axis, `depth = firstReach + secondReach − |centreDistance| + radiusSum`; the smallest wins and the normal takes the sign of `centreDistance`, positive when it is 0. Axes in this order, first wins a tie: the first core's, then the second's; a box gives its local x then y, a segment only its perpendicular `(-segmentY, segmentX) / length`, a zero-length segment or a point gives none. With no axis at all the normal is `(1, 0)` and the depth `radiusSum`.

`Obb`/`Obb` has no radius, so it is case 2 alone, and a negative depth on any axis is no value.

- [ ] **Step 4: Run to see them pass**

Run: `./spur test -R '^shapes2d\.'`
Expected: PASS.

- [ ] **Step 5: Docs**

- `shapes2d.md`: the struct in the world-shape types, and a `### Penetration` section after `### Overlap`: the six signatures, the normal's direction, "has a value exactly when `overlaps` is true, up to rounding at zero depth", containment gives the shortest way out, the fixed directions of step 3, no `Aabb` overload, header `oly/shapes2d/penetration.hpp`. In "In TypeScript", `Penetration` is a generated type.
- Glossary, Shapes table: "penetration: how deep two world shapes overlap and the direction that separates them in the shortest way" | `penetration`, `Penetration` | `Penetration` in the schema | `Penetration`.
- `CHANGELOG.md`, `### Added`: one line linking to `shapes2d.md#penetration`.

- [ ] **Step 6: Commit**

```bash
./spur format plugins/shapes2d/native/include/oly/shapes2d/penetration.hpp plugins/shapes2d/native/tests/penetration.cpp
git add plugins/shapes2d docs CHANGELOG.md
git commit -m "feat(shapes2d): penetration depth and normal of each world shape pair"
```

---

### Task 2: `essentials2d::propagateFrom`

**Files:**
- Modify: `plugins/essentials2d/native/include/oly/essentials2d/plugin.hpp`, `plugins/essentials2d/native/src/propagation.cpp`
- Test: `plugins/essentials2d/native/tests/transforms.cpp`, `contract_death.cpp`, `CMakeLists.txt`
- Modify: `docs/reference/plugins/essentials2d.md`, `docs/explanation/transforms.md`, `docs/reference/glossary.md`, `CHANGELOG.md`

**Interfaces:**
- Produces:
  ```cpp
  // Recomputes at once the WorldTransform of each root and of its descendants, each parent before its children.
  void propagateFrom(ecs::World& world, std::span<const ecs::Entity> roots);
  ```
  It takes the `World` so that `Hierarchy` stays inside `essentials2d`; a system that calls it is exclusive.

- [ ] **Step 1: Write the failing tests** (in `transforms.cpp`, with the `Fixture`)

- `propagateFrom updates a root, its child and its grandchild and leaves the others alone`: root `Position{10,0}`, `Rotation{π/2}`, `Scale{2,2}`; child `Position{1,0}`; grandchild `Position{1,0}`; another root with a child. After `fixture.step()`, write `Position{20,5}` to the first root and `Position{7,7}` to the other root, then `propagateFrom(world, {root})`. Expect `WorldTransform` `(20,5)`, child `(20,7)`, grandchild `(20,9)`; the other root and its child keep their old values and their `changeTickOf<WorldTransform>`.
- `propagateFrom agrees with the propagation`: a root with 3 levels of 3 children with distinct `Position`, `Rotation` and `Scale`; move the root, call `propagateFrom`, copy every `WorldTransform`, `fixture.step()`, expect bitwise-equal values.
- `propagateFrom keeps the WorldTransform of an entity without Position`: a root with only `WorldTransform{3,4,0,1,1}` and a child `Position{1,0}`: the root keeps it, the child is at `(4,4)`.
- Death cases, added to `cases` and to `CASES`: `propagate_from_dead_root`, substrings `{"propagateFrom", "e=", "dead"}`; `propagate_from_child`, substrings `{"propagateFrom", "e=", "has a Parent"}`.

- [ ] **Step 2: Run to see them fail**

Run: `./spur test -R '^essentials2d\.'`
Expected: build FAIL, `propagateFrom` is not a member of `oly::essentials2d`.

- [ ] **Step 3: Implement `propagateFrom` in `propagation.cpp`**

- Two asserts per root: `"propagateFrom e=%u:%u: the root is dead"` and `"propagateFrom e=%u:%u: the entity has a Parent, so it is not a root"`.
- Walk breadth-first with a `std::vector<ecs::Entity> pending` kept in `detail::Hierarchy`, cleared at the start, so a warm call allocates nothing. Test `has<HasChildren>` before the hash lookup in `Hierarchy::children`: most bodies have no child.
- Read through `tryGet<const T>`; write with `world.get<WorldTransform>`, which marks it. A root composes from `IdentityWorld`; extract the local-to-world composition that `propagateTransforms` does for a child into one function both use. An entity with no `Position` or no `WorldTransform` is not written and its children are still visited.
- A root must come out bitwise equal to what `propagateTransforms` writes. `compose` with the identity gives `0.0f + 1.0f * x - 0.0f * y`, which can turn `-0.0f` into `0.0f`; write roots directly from their locals, as the three root passes do.

- [ ] **Step 4: Run to see them pass**

Run: `./spur test -R '^essentials2d\.'`
Expected: PASS.

- [ ] **Step 5: Docs**

- `essentials2d.md`: a `## Functions` section with `propagateFrom` (what it does, the two contract errors, header `oly/essentials2d/plugin.hpp`, for exclusive systems or where you own the `World`), and a third item in "`WorldTransform` is up to date": "at once, for the roots given to `propagateFrom` and their descendants".
- `transforms.md`, "How `WorldTransform` stays current": one sentence, that a system which moves roots after `Propagation` calls `propagateFrom`, and that those entities are recomputed once more in the next step.
- Glossary, next to the propagation phase: "propagate from: recompute the `WorldTransform` of given roots and their descendants at once" | `essentials2d::propagateFrom` | — | —.
- `CHANGELOG.md`, `### Added`.

- [ ] **Step 6: Commit**

```bash
./spur format plugins/essentials2d/native/include/oly/essentials2d/plugin.hpp plugins/essentials2d/native/src/propagation.cpp plugins/essentials2d/native/tests/transforms.cpp plugins/essentials2d/native/tests/contract_death.cpp
git add plugins/essentials2d docs CHANGELOG.md
git commit -m "feat(essentials2d): propagateFrom recomputes given roots at once"
```

---

### Task 3: The response

**Files:**
- Modify: `plugins/physics2d/physics2d.oly`, `native/include/oly/physics2d/plugin.hpp`
- Modify: `native/src/collider_set.hpp`, `collider_index.cpp`, `detection.hpp`, `narrowphase.hpp`, `narrowphase.cpp`, `plugin.cpp`
- Create: `native/src/response.hpp`, `native/src/response.cpp`
- Test: create `native/tests/response.cpp`; modify `native/tests/determinism.cpp`, `contract_death.cpp`, `CMakeLists.txt`, `support/collision_fixture.hpp`

**Interfaces:**
- Consumes: `shapes2d::penetration` (Task 1), `essentials2d::propagateFrom` (Task 2).
- Produces (schema): `tag Sensor`; `resource ColliderSettings { cellSize: f32, penetrationSlop: f32 }`.
- Produces (`plugin.hpp`): `inline constexpr float DefaultPenetrationSlop = 0.01f;`
- Produces (systems in `Collision`): `physics2d.resolveContacts` after `physics2d.detectContacts`; `physics2d.propagateCorrected` after `resolveContacts`.
- Produces (internal):
  ```cpp
  // detection.hpp
  struct TouchingPair {
    ContactPair pair;
    uint32_t first;  // collider index of pair.first
    uint32_t second; // collider index of pair.second
  };

  // response.hpp
  struct SolidPair {
    uint32_t first;
    uint32_t second;
  };

  // Child is a blocker with a Parent, the only one that can share a hierarchy with a movable side.
  enum class ColliderRole : uint8_t { Unknown,
                                      Movable,
                                      Blocker,
                                      Child,
                                      Sensor };

  struct PairDepth {
    float depth;
    uint32_t pair; // index in blockedPairs
  };

  struct ResponseScratch {
    std::vector<ColliderRole> roles;     // per collider, Unknown until a pair needs it
    std::vector<float> displacementX, displacementY;
    std::vector<float> velocityX, velocityY;
    std::vector<uint32_t> movers;        // the movable colliders of the solid pairs, once each
    std::vector<SolidPair> bodyPairs;    // both sides move
    std::vector<SolidPair> blockedPairs; // one side moves
    std::vector<PairDepth> deepestFirst;
    std::vector<ecs::Entity> corrected;  // moved in this step
  };

  void resolvePairs(const ColliderSet& colliders, float slop, ResponseScratch& scratch);
  ```

- [ ] **Step 1: Carry the collider indices from detection, with no behaviour change**

`collectTouching` fills `std::vector<TouchingPair>`, sorted by `pairKeyLess` on `pair`; `DetectionScratch` keeps it for the response and a second `std::vector<ContactPair>` for `emitChanges` and the swap into `Contacts`. Move `shapeOf` from `collider_index.cpp` to `collider_set.hpp`.

Run: `./spur test -R '^physics2d\.'`
Expected: PASS, no test changed.

- [ ] **Step 2: Write the failing tests**

Fixture helpers: `addBody(entity, velocityX, velocityY)`, `position(entity)`, `velocity(entity)`. `S = 0.01` is the slop; positions compare with `Approx(...).epsilon(1e-4)`. New suite: `oly_add_test(MODULE physics2d NAME response SOURCES response.cpp SUPPORT engine/runtime/ecs/tests/support)`. A wall is `spawnBox(0, 0, 1, 10)` with no `Body` unless said.

| Test case | Scene and steps | Expected |
|---|---|---|
| `a body stops at a wall and keeps its tangential velocity`, for each body shape of extent 1 on x: circle r 1, box 1×1, capsule with half length 0.5 and radius 0.5 | body at `(2.5, 0)`, velocity `(-60, 30)`, 1 step | position `(2 − S, 0.5)`, velocity `(0, 30)`, the pair in `Contacts` |
| the same wall as a capsule (half length 10, radius 1, angle π/2) and as a circle (r 1, body velocity `(-60, 0)`) | same | x `2 − S`, velocity x `0` |
| `two bodies share the correction and their normal velocity` | circles r 1 at `(0,0)` velocity `(60,10)` and `(2.5,0)` velocity `(-30,10)`, 1 step | overlap before the correction 1.0; positions x `1 − 0.495` and `2 + 0.495`; both velocities `(15,10)` |
| `bodies that separate keep their velocity` | circles r 1 at `(0,0)` velocity `(-6,0)` and `(1,0)` velocity `(6,0)` | separated to `2 − S`; velocities unchanged |
| `only a Body without Parent moves`, subcases | (a) two overlapping circles with no `Body`; (b) a circle with `Body` and a `Parent` far away, over a wall; (c) a free body over a child collider | (a) neither moves; (b) it does not move; (c) only the free body moves |
| `a sensor reports and blocks nothing`, `Sensor` on the wall, then on the body | body crosses the wall, velocity `(-60,0)` | position and velocity as without a wall; the pair in `Contacts`; one `ContactBegan` |
| `Sensor added and removed at run time is obeyed in the next step` | body at `(2 − S, 0)`, velocity set to `(-30, 0)` before each step; add `Sensor` to the wall, 1 step; remove it, 1 step | x `1.5 − S`; then back to `2 − S` |
| `a pair refused by the masks is not corrected` | `Collider{1,1}` body over `Collider{2,2}` wall | does not move |
| `a collider without Body moved by the game pushes a body` | wall `Position` written from x 0 to 1.5 in a test; body circle r 1 at `(2.2, 0)`, velocity 0 | body x `3.5 − S`, velocity 0 |
| `a body in an inner corner ends outside both walls` | walls `spawnBox(-1, 0, 1, 10)` and `spawnBox(0, -1, 10, 1)`; box 1×1 at `(1.2, 1.2)`, velocity `(-60,-60)` | position `(1 − S, 1 − S)`, velocity `(0,0)` |
| `a body with a solid child collider does not drift` | body at the origin with a child circle overlapping it, 60 steps | position exactly `(0,0)`; the pair in `Contacts` |
| `a body fully inside a thick wall leaves by the shortest side` | wall `spawnBox(0,0,10,10)`, circle r 1 at `(7,0)`, 1 step | `(11 − S, 0)` |
| `bodies at the same position separate` | two circles r 1 at `(5,5)`, 1 step | distance `2 − S`, every value finite |
| `a slop of zero leaves the body touching` | slop 0, circle pressed at velocity `(-60,0)`, set again before each of 10 steps | x `2` within `1e-4` after each step |
| `UpdateAfter and a ContactBegan handler see the corrected state`, with a child at local `(0, 3)` on the body | a test system in `UpdateAfter` and the handler copy `Position`, `Body`, `WorldTransform` of the body and `WorldTransform` of the child | body x `2 − S` in all; child at body + `(0,3)`; velocity x 0 |
| `nothing is marked as changed in a world at rest` | overlapping colliders with no `Body`, one `Sensor`, a root with a child; a system in `UpdateAfter` counts rows of `Query<const WorldTransform, Changed<WorldTransform>>` | 0 in each step from the second on |
| `the default slop is inserted` | 1 step | `penetrationSlop == DefaultPenetrationSlop` |

Death case `penetration_slop_invalid` (slop `-1`), substrings `{"resolveContacts", "ColliderSettings", "penetrationSlop"}`.

- [ ] **Step 3: Run to see them fail**

Run: `./spur test -R '^physics2d\.'`
Expected: build FAIL, `Sensor` and `penetrationSlop` not declared.

- [ ] **Step 4: Add the schema entries, the constant and `resolvePairs`**

`resolvePairs` makes `PassCount = 4` passes (a named constant, commented as an initial value that was not measured). Each pass:

1. `bodyPairs` in order: correct each.
2. Measure the depth of every `blockedPairs` entry with the displacements so far; keep those above the slop in `deepestFirst`; sort by depth descending, then `pair` ascending (a total order, so `std::sort` is deterministic and allocates nothing); correct each in that order.

A pass that corrects nothing ends the loop: the next ones would see the same input.

Correcting a pair measures `penetration` again with both shapes translated by their displacement (`penetrationBetween(colliders, first, second, scratch)`, over `shapeOf`; swap the sides when the kinds are out of the order of the overloads, and negate the normal). No value, or `depth <= slop`: skip. Otherwise, with `n` from first to second and `correction = depth − slop`:
- both move: first by `−n × correction / 2`, second by `+n × correction / 2`; if `dot(v1, n) − dot(v2, n) > 0`, set both normal components to their average;
- one moves: it takes the whole correction away from the other; with `into` the unit vector from the mover to the blocker, if `dot(v, into) > 0`, subtract `into × dot(v, into)`. The blocker's velocity counts as 0.

- [ ] **Step 5: Add the two systems**

```cpp
void resolveContacts(
  app::Res<const ColliderSettings> settings,
  app::Res<const ColliderIndex> index,
  app::Res<const DetectionScratch> detection,
  app::Res<ResponseScratch> scratch,
  app::Lookup<essentials2d::Position> positions,
  app::Lookup<Body> bodies,
  app::Lookup<const Body> currentBodies,
  app::Lookup<const essentials2d::Parent> parents,
  app::Lookup<const Sensor> sensors);

void propagateCorrected(ecs::World& world);
```

- Assert `"resolveContacts: ColliderSettings penetrationSlop=%g must be finite and >= 0"`.
- Clear every list first, `corrected` included: a step with no pair must not propagate the bodies of the last one.
- A collider is movable when it has `Body` and `Position`, no `Parent` and no `Sensor`. `roles` keeps the answer, so each collider is looked up once per step, not once per pair.
- Drop a pair with a `Sensor` side, with no movable side, or of one hierarchy. A movable side has no `Parent`, so it is its own root: only a `Child` side walks up, and the pair is dropped when its root is the movable side. Keep the order of `TouchingPair`.
- After `resolvePairs`, for each of `movers`: add a non-zero displacement to `Position` and append the entity to `corrected`; write `Body` only when a velocity component changed.
- `propagateCorrected` is exclusive because `propagateFrom` takes the `World`. It returns at once when `corrected` is empty. It is a system of its own so that `systemTimings()` reports it apart.

- [ ] **Step 6: Keep the detection tests about detection**

In `determinism.cpp`, `the contacts equal the pairs of an all-pairs test at every cell size`, the two `queries equal a brute-force scan` cases and `a warm step allocates nothing` compare with, or rest at, the poses of detection, and their scenes have `Body`. Give `Spec` a `bool sensor = false`, make `spawnSpec` add `Sensor` when it is set, and set it in those four scenes. Change no expected value.

- [ ] **Step 7: Run to see them pass**

Run: `./spur test -R '^physics2d\.'`
Expected: PASS.

- [ ] **Step 8: Commit**

```bash
./spur format plugins/physics2d/native/src/*.?pp plugins/physics2d/native/include/oly/physics2d/plugin.hpp plugins/physics2d/native/tests/*.cpp plugins/physics2d/native/tests/support/collision_fixture.hpp
git add plugins/physics2d
git commit -m "feat(physics2d): separate solid colliders after detection"
```

---

### Task 4: Behaviour over many steps and determinism

**Files:**
- Create: `plugins/physics2d/native/tests/response_steps.cpp`; modify `plugins/physics2d/native/tests/CMakeLists.txt`
- Modify: `plugins/physics2d/native/tests/determinism.cpp`
- Modify if a test fails: `plugins/physics2d/native/src/response.cpp`

**Interfaces:**
- Consumes: the systems and helpers of Task 3. The scenes drive velocity with a test system in `app::Update` that writes `Body` from a `Drive { float velocityX, velocityY; }` component, as a game would.

- [ ] **Step 1: Write the tests**

| Test case | Scene | Expected |
|---|---|---|
| `a body pressed on a wall keeps one contact` | wall and circle of Task 3, `Drive{-60, 0}`, 120 steps | one `ContactBegan`, no `ContactEnded` |
| `a body slides over aligned tiles without losing speed`, for a circle r 1 and a box 1×1, for velocity x `+60` and `-60`, for tile rows starting at x 0 and x 4096 | 40 boxes of half size 2 with centres 4 apart, tops at y 0; body at y 1, at the middle of the row plus 0.3 in the direction of travel (so it overlaps the next tile by a 0.3 sliver, thinner than the 0.5 it sinks), `Drive{±60, -30}`, 60 steps | after every step velocity is exactly `(±60, 0)` and y is in `[1 − S − 1e-3, 1]`; over the run x advances 60 within `0.05` |
| `a crowd does not push a body into a wall it touches` | wall `spawnBox(-9, 0, 10, 10)` (surface at x 1; thick, so a pushed body never passes its middle); circle r 1 resting at x `2 − S`; 8 circles r 1 in a row behind it, 1.9 apart, all `Drive{-60, 0}`, 120 steps | the first body's x `>= 2 − S − 1e-3` after every step |
| `a body pushed into a wall it did not touch is out after the next step` | the same wall; circle T r 1 at x 2.5; circle P r 1 at x 2.6; no velocity; 2 steps | after step 1 T is inside the wall (x `< 2 − S`); after step 2 T's x `>= 2 − S − 1e-3` |
| `a body squeezed between two walls stays bounded` | walls of half size 10 with surfaces at x −0.5 and 0.5, circle r 1 at `(0,0)`, 120 steps | x finite and in `[-1, 1]`, y exactly 0, after every step |

In `determinism.cpp`:
- `runScene` also folds `Body` and `WorldTransform`, so the 1 and 8 thread case covers the response; add a check that at least one `Body` changed from its spec, which proves the response ran.
- `a warm step with corrections allocates nothing`, on 1 and 8 threads: 500 walls with a circle pressed on each by a `Drive`, plus 250 pairs of circles driven into each other; 20 steps; the last 10 differences are 0, and every `Body` driven into a wall ends with velocity x 0.

- [ ] **Step 2: Run them**

Run: `./spur test -R '^physics2d\.'`
Expected: PASS. If one fails, debug the response with `superpowers:systematic-debugging`; do not relax the expected value. The number of passes may change only when a test shows that 4 is wrong (spec §6); record the new number and that reason in the constant's comment.

- [ ] **Step 3: Prove that the seam test detects the snag**

Temporarily keep `deepestFirst` in pair order instead of sorting, run `./spur test -R '^physics2d\.response_steps'`, and expect the tile case to FAIL. Undo. If it still passes, the row does not produce the sliver: change the spawn order of the tiles until it fails without the sort.

- [ ] **Step 4: Commit**

```bash
./spur format plugins/physics2d/native/tests/response_steps.cpp plugins/physics2d/native/tests/determinism.cpp
git add plugins/physics2d
git commit -m "test(physics2d): resting, sliding, crowds and determinism of the response"
```

---

### Task 5: Benchmark

**Files:**
- Create: `plugins/physics2d/native/bench/response.cpp`; modify `plugins/physics2d/native/bench/CMakeLists.txt` (`oly_add_bench(MODULE physics2d NAME response SOURCES response.cpp)`)
- Create: `docs/reference/benchmarks/physics2d/response.json`
- Modify: `docs/reference/benchmarks/physics2d/README.md`, `docs/reference/benchmarks/README.md`, `docs/how-to/contributor/run-benchmarks.md`

- [ ] **Step 1: Write the benchmarks**

The scene of `bench/contacts.cpp` (copy `Scene` and `latticePositions`: circles r 2, spacing 3, jitter ±1.5, seed 7), each with a `Body{0, 0}` and a `Home { float x, y; }`. A system in `app::Update` writes `Position` from `Home` and zeroes `Body`, so every measured step has the same contacts and corrections.

- `BM_StepWithBodies/N/threads` and `BM_StepWithSensors/N/threads` (every collider a `Sensor`), N ∈ {1000, 10000, 100000}, threads ∈ {1, 8}, in milliseconds.
- Both run with `engine.setTimingEnabled(true)` and report as counters the mean milliseconds per step of `physics2d.resolveContacts` and `physics2d.propagateCorrected`, from `systemTimings()`.
- Counters `contacts` and `per_collider`, as in `contacts.cpp`.

- [ ] **Step 2: Build and run in release**

```bash
PRESET=release ./spur build
./spur dev ./build/release/bench/physics2d_bench_response --benchmark_repetitions=5 --benchmark_report_aggregates_only=true --benchmark_out=docs/reference/benchmarks/physics2d/response.json
```

Expected: the JSON holds the aggregates of 12 benchmarks.

- [ ] **Step 3: Write the record**

A `## Response` section in the form of `## Queries`: commit, command, machine, scene; a table per N and threads with both steps, their difference, `resolveContacts`, `propagateCorrected` and the coefficient of variation. Say that every body is corrected in every step, so it is a dense worst case. No pass target. Add the executable to the two lists.

- [ ] **Step 4: Commit**

```bash
./spur format plugins/physics2d/native/bench/response.cpp
git add plugins/physics2d/native/bench docs
git commit -m "bench(physics2d): cost of the contact response"
```

---

### Task 6: `physics2d` docs, glossary, changelog

**Files:**
- Modify: `docs/reference/plugins/physics2d.md`, `docs/reference/plugins/README.md`, `docs/reference/limits.md`, `docs/reference/glossary.md`, `docs/explanation/architecture/plugins.md`, `docs/README.md`, `CHANGELOG.md`

- [ ] **Step 1: `physics2d.md`**

- Intro: replace "It does not move colliders apart".
- `### Sensor` under Components; the table of spec §5.1 under a new `## Contact response` section, with: the hierarchy rule, how the correction and the velocity are shared, "to make an entity immovable, leave `Body` out", a platform without `Body` pushes.
- `### ColliderSettings`: the new field, default `0.01` (`DefaultPenetrationSlop`), how to pick it (far below what the player sees, above the rounding of the game's coordinates), `0` may make resting contacts flicker, the contract error.
- What each reader sees (spec §5.6): `Contacts` and the events hold the pairs before the correction; handlers and `UpdateAfter` see the corrected `Position`, `Body` and `WorldTransform`, so the velocity at impact is gone; `ColliderIndex` holds the poses of detection. Correct the `ColliderIndex` "When it answers" item to match.
- Systems: rows for `physics2d.resolveContacts` and `physics2d.propagateCorrected` (exclusive, so a game's system in `Collision` needs a `before` or `after` against it).
- Limits: replace "There is no response" with: a body pushed into a wall it was not touching is inside for one step; a dense crowd takes several steps to spread, and its spread follows entity keys, so the spawn order changes it; no mass, friction, restitution or rotation; a collider with a `Parent` is never pushed; `physics2d.integrate` marks the `Position` of every `Body` each step, still ones included. Link the cost to the benchmark record.
- In TypeScript: `Sensor` is in the generated module.

- [ ] **Step 2: The other pages**

- `limits.md`: the "Collision and separation" line becomes "**Solid bodies are kinematic.** `physics2d` separates colliders and removes the velocity between them; it has no mass, friction, bounce, rotation or continuous collision", linked to `physics2d.md#limits`.
- `architecture/plugins.md`, `## physics2d`: add the response and the two systems; remove "Separation is not built".
- `plugins/README.md` row: add `Sensor` and the separation. `docs/README.md`: extend the question of the `physics2d` row.
- Glossary, Plugins table: "sensor: a collider that reports contacts and blocks nothing" (`oly::physics2d::Sensor`, the same name in the schema and TypeScript); "contact response: the step after detection that separates solid colliders and removes the velocity between them" (no public name); "slop: the depth the contact response leaves on purpose, so a resting contact does not flicker" (`ColliderSettings::penetrationSlop`).
- `CHANGELOG.md`: `### Breaking`: `physics2d` colliders are solid by default (add `Sensor` to keep the report only); `ColliderSettings` has a second field. `### Added`: the response, `Sensor`, `DefaultPenetrationSlop`.

- [ ] **Step 3: Check**

```bash
./spur dev python3 -I tools/check_links.py --root .
./spur format-check
./spur test -R '^(shapes2d|essentials2d|physics2d)\.'
./spur wasm cmake --preset wasm-debug
./spur wasm cmake --build --preset wasm-debug --target oly_physics2d
./spur ts
```

Expected: no broken link, no format difference, all PASS, the plugin compiles for `web`, and the TypeScript builds. The last two are builds, not tests; `./spur ts` generates the types of the plugins a web game uses, `physics2d` and `shapes2d` among them, so check that `Sensor`, `penetrationSlop` and `Penetration` are in the generated files.

- [ ] **Step 4: Commit**

```bash
git add docs CHANGELOG.md
git commit -m "docs(physics2d): solid bodies, sensors and the contact response"
```
