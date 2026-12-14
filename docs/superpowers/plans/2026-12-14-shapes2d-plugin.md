# `shapes2d` plugin Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** An engine plugin `shapes2d` with four 2D shapes (circle, AABB, OBB, capsule), pure geometry functions (`pose`, `bounds`, `contains`, `overlaps`) and one shape component per shape kind.

**Architecture:** The shapes are `struct`s in `plugins/shapes2d/shapes2d.oly`, generated for C++ and TS. The functions are header-only C++ in `oly/shapes2d/geometry.hpp`, `inline`, with no ECS. The plugin has no `src/*.cpp` and no `plugin.hpp`, so it is an `INTERFACE` library; `OlyPlugin.cmake` changes to accept that for an engine plugin.

**Tech Stack:** C++20, CMake (`oly_add_engine_plugin`), `oly-schema`, doctest, the `contract_death` protocol. Everything runs in Docker through `./spur`.

**Spec:** `docs/superpowers/specs/2026-12-14-shapes2d-plugin-design.md`

## Global Constraints

- `engine/` never depends on `plugins/`; a plugin includes only public headers of the modules and plugins it declares; no game names in `plugins/`.
- The geometry layer has no ECS: `geometry.hpp` includes only the standard library, `oly/core/assert.hpp`, `oly/essentials2d/schema.generated.hpp` and `oly/shapes2d/schema.generated.hpp`.
- No `switch` on a shape kind anywhere: one function overload per shape type.
- Every overlap test is exact (closed form). No iteration, no tolerance, no GJK.
- Shapes are closed sets: touching borders overlap, a point on the border is contained. Compare squared distances with `<=`.
- Scale: box `halfWidth * |scaleX|`, `halfHeight * |scaleY|`; circle `radius * max(|scaleX|, |scaleY|)`; capsule `halfLength * |scaleX|`, `radius * |scaleY|`.
- Rotation convention: local `(lx, ly)` goes to world `center + lx * (cosine, sine) + ly * (-sine, cosine)`. World to local: `lx = dx * cosine + dy * sine`, `ly = -dx * sine + dy * cosine`. The capsule segment lies on local X.
- Negative sizes are a precondition violation: `OLY_ASSERT` in `pose` and `poseAxisAligned`. Zero sizes are valid.
- Code style: `docs/reference/contributor/code-style.md` and the `code-style` skill (blank lines, comments). Format with `./spur format <files>`; `./spur format-check` must pass.
- New tests through the `add-test-case` skill. Public API changes update `docs/` and `CHANGELOG.md` `## Unreleased` in the same task, following `docs/reference/contributor/docs-style.md` ("Reference: plugin", "The changelog").
- Commits in English, ending with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Review Focus

1. **OBB–OBB (and AABB–OBB) separated only on the second box's axes.** A rotated box near the corner of an axis-aligned box: the world axes overlap, only the rotated box's axis separates. A SAT with 2 axes says "overlap". Test in Task 5.
2. **A capsule that crosses a box with both endpoints outside.** Endpoint-only checks say "separated". Test in Task 5 (both `Aabb` and `Obb`).
3. **Parallel and collinear capsule segments, and zero-length segments.** The usual segment–segment formula divides by zero or picks the wrong closest pair. Tests in Task 4.
4. **Degenerate shapes as a point:** zero radius circle, zero-length capsule with zero radius, zero-size box. They must still touch and be contained exactly. Tests in Tasks 3, 4 and 5.
5. **`bounds` of a box posed at a negative angle or an angle above 2π.** Using `cosine`/`sine` without `std::abs` gives a box that misses corners. Test in Task 2.

---

## File Structure

| File | Responsibility |
|---|---|
| `cmake/OlyPlugin.cmake` (modify) | accept an engine plugin with no `src/*.cpp` as `INTERFACE` when it has no `plugin.hpp` |
| `plugins/CMakeLists.txt` (modify) | `add_subdirectory(shapes2d/native)` for every environment |
| `plugins/shapes2d/shapes2d.oly` | local shapes, components, world shapes |
| `plugins/shapes2d/native/CMakeLists.txt` | the plugin target and its tests |
| `plugins/shapes2d/native/include/oly/shapes2d/geometry.hpp` | `pose`, `poseAxisAligned`, `bounds`, `contains`, `overlaps`, and their helpers in `namespace detail` |
| `plugins/shapes2d/native/tests/CMakeLists.txt` | suites `components`, `geometry`, `overlap`; `contract_death` |
| `plugins/shapes2d/native/tests/components.cpp` | the shape components on entities, posed from a propagated `WorldTransform` |
| `plugins/shapes2d/native/tests/geometry.cpp` | `pose`, `poseAxisAligned`, `bounds`, `contains` |
| `plugins/shapes2d/native/tests/overlap.cpp` | the 10 `overlaps` pairs |
| `plugins/shapes2d/native/tests/contract_death.cpp` | negative sizes |
| `docs/reference/plugins/shapes2d.md` + `README.md` row | reference page |
| `docs/reference/glossary.md`, `docs/reference/cmake.md`, `docs/explanation/architecture/plugins.md`, `CHANGELOG.md` | docs |

One header, as the spec fixes (§5.1). If it passes ~400 lines, the builder may move the `detail` helpers to `oly/shapes2d/detail/distance.hpp`; the public include stays `geometry.hpp`.

---

### Task 1: Build change, plugin skeleton and components

**Files:**
- Modify: `cmake/OlyPlugin.cmake:127-135` (the `pluginSources` branch in `_oly_add_plugin_target`), and the comment above the function (line ~125)
- Modify: `plugins/CMakeLists.txt`
- Create: `plugins/shapes2d/shapes2d.oly`, `plugins/shapes2d/native/CMakeLists.txt`, `plugins/shapes2d/native/tests/CMakeLists.txt`, `plugins/shapes2d/native/tests/components.cpp`
- Modify docs: `docs/reference/cmake.md:86-97`, `docs/explanation/architecture/plugins.md:31`
- Create docs: `docs/reference/plugins/shapes2d.md`; modify `docs/reference/plugins/README.md`, `docs/reference/glossary.md`, `CHANGELOG.md` (`### Added` under `## Unreleased`)

**Interfaces:**
- Produces: CMake target `oly::shapes2d` (`INTERFACE`); header `oly/shapes2d/schema.generated.hpp` with, in `oly::shapes2d`: `Circle { float radius; }`, `Box { float halfWidth; float halfHeight; }`, `Capsule { float halfLength; float radius; }`, components `CircleShape { Circle circle; }`, `BoxShape { Box box; }`, `CapsuleShape { Capsule capsule; }`, and world structs `WorldCircle { centerX, centerY, radius }`, `Aabb { minX, minY, maxX, maxY }`, `Obb { centerX, centerY, halfWidth, halfHeight, cosine, sine }`, `WorldCapsule { startX, startY, endX, endY, radius }`, all `float`, in that field order.

- [ ] **Step 1: Write `plugins/shapes2d/shapes2d.oly`** with exactly the schema of spec §5.2 (local structs, the three components, the four world structs).

- [ ] **Step 2: Write the plugin and test CMake files.**

`plugins/shapes2d/native/CMakeLists.txt`:

```cmake
oly_add_engine_plugin(NAME shapes2d SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/../shapes2d.oly DEPENDS core ecs PLUGINS essentials2d)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
```

`DEPENDS core ecs`, not only `ecs` as the spec writes: `geometry.hpp` uses `OLY_ASSERT` (`oly/core/assert.hpp`) and the generated header includes `oly/core/identity.hpp` and `oly/ecs/entity.hpp`; the plugin rule allows only headers of declared modules.

`plugins/shapes2d/native/tests/CMakeLists.txt` (this task adds only the first line; Tasks 2–5 add the others):

```cmake
oly_add_test(MODULE shapes2d NAME components SOURCES components.cpp SUPPORT engine/runtime/ecs/tests/support)
```

Add `add_subdirectory(shapes2d/native)` to `plugins/CMakeLists.txt` after `essentials2d`, outside the `EMSCRIPTEN` and native-host conditions.

- [ ] **Step 3: Write the failing test** in `components.cpp`:

```cpp
#include <doctest/doctest.h>

#include "components.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/shapes2d/schema.generated.hpp"

TEST_CASE("an entity carries a shape component next to its transform") {
  oly::ecs::World world;

  const oly::ecs::Entity circle = world.spawn(oly::essentials2d::Position{1.0f, 2.0f}, oly::shapes2d::CircleShape{{0.5f}});
  const oly::ecs::Entity box = world.spawn(oly::essentials2d::Position{3.0f, 4.0f}, oly::shapes2d::BoxShape{{2.0f, 1.0f}});
  const oly::ecs::Entity capsule = world.spawn(oly::essentials2d::Position{5.0f, 6.0f}, oly::shapes2d::CapsuleShape{{3.0f, 0.25f}});
  CHECK_INVARIANTS(world);

  CHECK(world.get<oly::shapes2d::CircleShape>(circle).circle.radius == 0.5f);
  CHECK(world.get<oly::shapes2d::BoxShape>(box).box.halfHeight == 1.0f);
  CHECK(world.get<oly::shapes2d::CapsuleShape>(capsule).capsule.halfLength == 3.0f);
}
```

- [ ] **Step 4: Run it and see configure fail**

Run: `./spur test -R '^shapes2d\.'`
Expected: configure stops with `plugin shapes2d: no src/*.cpp; an engine plugin defines oly::shapes2d::Plugin`.

- [ ] **Step 5: Change `_oly_add_plugin_target`.** Compute whether `include/${headerDirectory}/plugin.hpp` exists before the `pluginSources` branch (reuse it for `installInclude` further down). The `FATAL_ERROR` stays only for `isEngine AND plugin.hpp exists AND no sources`, with the message `plugin ${name}: has plugin.hpp but no src/*.cpp; an engine plugin with an install defines oly::${name}::Plugin`. Every other no-source case becomes `INTERFACE`. Update the comment above the function: an engine plugin with no `src/*.cpp` and no `plugin.hpp` is an `INTERFACE` library.

- [ ] **Step 6: Run the suite and see it pass**

Run: `./spur test -R '^shapes2d\.'`
Expected: `shapes2d.components` passes, 1 test case.

- [ ] **Step 7: Check that the remaining error still fires.** Create an empty `plugins/shapes2d/native/include/oly/shapes2d/plugin.hpp`, run `./spur test -R '^shapes2d\.'`, expect the new `FATAL_ERROR` message at configure, then delete the file and run again (passes).

- [ ] **Step 8: Docs.**
  - `cmake.md`: the "sources" row reads `src/*.cpp`, at least one with a `plugin.hpp` | optional; the "library" row for an engine plugin reads static; `INTERFACE` with no `src/*.cpp`.
  - `plugins.md:31`: an engine plugin with a `plugin.hpp` must have `src/*.cpp` defining `oly::<name>::Plugin`; with neither it is an `INTERFACE` library.
  - `docs/reference/plugins/shapes2d.md`, in the form of `physics2d.md`: intro, "Turn it on" (`PLUGINS shapes2d`, brings `essentials2d`; table: target `oly::shapes2d`, headers `oly/shapes2d/geometry.hpp` and `oly/shapes2d/schema.generated.hpp`, no install, environments `native` and `web`), "Shapes" (local and world structs), "Components" (the three, with the one-shape-per-entity contract and "no offset: use a child entity with `Parent`"), "In TypeScript" (types only; the functions are C++). Tasks 2–5 add a "Functions" section.
  - `README.md` row: `[shapes2d](shapes2d.md)` | shapes (circle, box, capsule), the components `CircleShape`, `BoxShape`, `CapsuleShape` and the geometry functions | `PLUGINS shapes2d` (brings `essentials2d`) | `native`, `web`.
  - Glossary: a `## Shapes` section in the table format of the others, rows for shape, local shape, world shape, AABB, OBB, capsule, pose, bounds.
  - `CHANGELOG.md` `### Added`: one entry for the plugin and one for the CMake change, each with a link to its page.

- [ ] **Step 9: Format and commit**

```bash
./spur format plugins/shapes2d/native/tests/components.cpp
git add cmake/OlyPlugin.cmake plugins/CMakeLists.txt plugins/shapes2d docs CHANGELOG.md
git commit -m "feat(shapes2d): add the plugin with its shapes and components"
```

---

### Task 2: `pose`, `poseAxisAligned`, `bounds`

**Files:**
- Create: `plugins/shapes2d/native/include/oly/shapes2d/geometry.hpp`
- Create: `plugins/shapes2d/native/tests/geometry.cpp`, `plugins/shapes2d/native/tests/contract_death.cpp`
- Modify: `plugins/shapes2d/native/tests/CMakeLists.txt`, `components.cpp`, `docs/reference/plugins/shapes2d.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: the Task 1 structs; `oly::essentials2d::WorldTransform { x, y, angle, scaleX, scaleY }`.
- Produces, in `oly::shapes2d`, all `inline`:
  - `WorldCircle pose(const Circle& circle, const essentials2d::WorldTransform& transform)`
  - `Obb pose(const Box& box, const essentials2d::WorldTransform& transform)`
  - `WorldCapsule pose(const Capsule& capsule, const essentials2d::WorldTransform& transform)`
  - `Aabb poseAxisAligned(const Box& box, const essentials2d::WorldTransform& transform)` (ignores `angle`)
  - `constexpr Aabb bounds(const WorldCircle&)`, `constexpr Aabb bounds(const Aabb&)`, `Aabb bounds(const Obb&)`, `constexpr Aabb bounds(const WorldCapsule&)`

- [ ] **Step 1: Register the suite and the death cases** in `tests/CMakeLists.txt`:

```cmake
oly_add_test(MODULE shapes2d NAME geometry SOURCES geometry.cpp)

oly_add_contract_death(MODULE shapes2d SOURCE contract_death.cpp
  CASES pose_circle_negative_radius pose_box_negative_half_width pose_axis_aligned_negative_half_height pose_capsule_negative_half_length)
```

- [ ] **Step 2: Write the failing tests** in `geometry.cpp`. One `TEST_CASE` per row; `Approx` only where the row says so (sine/cosine of a non-trivial angle), `==` elsewhere. `QuarterTurn = std::numbers::pi_v<float> / 2`.

| Test case | Input | Expected |
|---|---|---|
| "pose scales a circle by the larger absolute scale" | `Circle{1.5f}`, `WorldTransform{3, 4, 1.0f, 2, -5}` | `WorldCircle{3, 4, 7.5f}` |
| "pose places an unrotated box" | `Box{2, 1}`, `{10, 20, 0, 1, 1}` | `Obb{10, 20, 2, 1, 1, 0}` |
| "pose scales a box per axis and ignores the sign" | `Box{2, 4}`, `{0, 0, 0, -3, 0.5f}` | `halfWidth == 6`, `halfHeight == 2` |
| "pose keeps the cosine and sine of a quarter turn" | `Box{2, 1}`, `{0, 0, QuarterTurn, 1, 1}` | `cosine == Approx(0)`, `sine == Approx(1)` |
| "poseAxisAligned ignores the angle" | `Box{2, 1}`, `{10, 20, 0.7f, 2, 3}` | `Aabb{6, 17, 14, 23}` |
| "pose lays an unrotated capsule on X" | `Capsule{3, 1}`, `{1, 2, 0, 2, -0.5f}` | `WorldCapsule{-5, 2, 7, 2, 0.5f}` |
| "pose turns a capsule a quarter turn" | `Capsule{3, 1}`, `{0, 0, QuarterTurn, 1, 1}` | start `≈ (0, -3)`, end `≈ (0, 3)`, `radius == 1` |
| "bounds of a circle" | `WorldCircle{1, 2, 3}` | `Aabb{-2, -1, 4, 5}` |
| "bounds of an aabb is itself" | `Aabb{-1, -2, 3, 4}` | same |
| "bounds of an obb at a quarter turn swaps the extents" | `Obb{0, 0, 2, 1, 0, 1}` | `Aabb{-1, -2, 1, 2}` |
| "bounds of an obb at an arbitrary angle" | `pose(Box{2, 1}, {0, 0, 0.5f, 1, 1})` | `maxX == Approx(2·cos 0.5 + sin 0.5)`, `maxY == Approx(2·sin 0.5 + cos 0.5)`, `minX == -maxX`, `minY == -maxY` |
| "bounds of a capsule" | `WorldCapsule{-1, 0, 3, 2, 0.5f}` | `Aabb{-1.5f, -0.5f, 3.5f, 2.5f}` |
| "bounds of a box holds its corners at any angle" (Review Focus 5) | `Box{2, 1}` posed at angles `-2.5f`, `7.0f`, `0.3f`, center `(1, -1)` | each of the 4 corners, computed in the test with the rotation convention, satisfies `min - 1e-5f <= corner <= max + 1e-5f` on both axes |

Also, at file scope, pinning the `constexpr` contract:

```cpp
static_assert(oly::shapes2d::bounds(oly::shapes2d::WorldCircle{1.0f, 2.0f, 3.0f}).maxY == 5.0f);
```

- [ ] **Step 3: Write the failing death cases** in `contract_death.cpp`, copying the harness of `plugins/essentials2d/native/tests/contract_death.cpp` (handler, `Case`, `main`) with no `Fixture`. Each function calls one `pose` with one negative size and an identity transform `{0, 0, 0, 1, 1}`; every other size is valid. Required substrings:

| Case | Call | Substrings |
|---|---|---|
| `pose_circle_negative_radius` | `pose(Circle{-1}, ...)` | `"pose"`, `"shapes2d::Circle"`, `"negative"` |
| `pose_box_negative_half_width` | `pose(Box{-1, 1}, ...)` | `"pose"`, `"shapes2d::Box"`, `"negative"` |
| `pose_axis_aligned_negative_half_height` | `poseAxisAligned(Box{1, -1}, ...)` | `"poseAxisAligned"`, `"shapes2d::Box"`, `"negative"` |
| `pose_capsule_negative_half_length` | `pose(Capsule{-1, 1}, ...)` | `"pose"`, `"shapes2d::Capsule"`, `"negative"` |

- [ ] **Step 4: Run and see them fail**

Run: `./spur test -R '^shapes2d\.'`
Expected: build fails, `geometry.hpp` not found.

- [ ] **Step 5: Implement the six functions** in `geometry.hpp` (`#pragma once`, one `namespace oly::shapes2d` block). Assert messages: `"pose: shapes2d::Circle radius=%g is negative"`, `"pose: shapes2d::Box halfWidth=%g halfHeight=%g is negative"`, `"poseAxisAligned: shapes2d::Box ..."` (same form), `"pose: shapes2d::Capsule halfLength=%g radius=%g is negative"`. `bounds(Obb)`: half extents `halfWidth·|cosine| + halfHeight·|sine|` on X and `halfWidth·|sine| + halfHeight·|cosine|` on Y. `pose(Box)` computes `std::cos`/`std::sin` once; one comment there says why the `Obb` stores them (the per-pair functions pay no trigonometry). One comment on the circle's scale: the larger scale, because an ellipse is out of scope and the larger circle never misses an overlap the sprite shows.

- [ ] **Step 6: Run and see them pass**

Run: `./spur test -R '^shapes2d\.'`
Expected: `shapes2d.geometry` passes (13 cases), the 4 `shapes2d.contract_death.*` pass. Then run `./spur dev ./build/debug-asan/tests/shapes2d_contract_death pose_circle_negative_radius` and read the printed message: it is the `pose` assert of `Circle`.

- [ ] **Step 7: Add the ECS path test** to `components.cpp` (spec §5.4: the path collision will take). A local `Fixture` like `plugins/physics2d/native/tests/integration.cpp` (installs `essentials2d::Plugin`, `frame(0.0)`, `step`). Arrange: entity A with `Position{5, -3}`, `Rotation{0}`, `Scale{2, 1}`, `BoxShape{{1, 2}}`; parent P with `Position{5, -3}`, `Rotation{QuarterTurn}`; child C with `Position{2, 0}`, `Parent{P}`, `CircleShape{{1}}`. Act: `fixture.step(1)`. Assert:

```cpp
const oly::shapes2d::Aabb boxBounds = oly::shapes2d::bounds(oly::shapes2d::pose(fixture.world.get<oly::shapes2d::BoxShape>(box).box, fixture.world.get<oly::essentials2d::WorldTransform>(box)));
```

equals `Aabb{3, -5, 7, -1}`, and the child's `bounds(pose(circle, worldTransform))` is `≈ Aabb{4, -2, 6, 0}`. `CHECK_INVARIANTS(fixture.world)` at the end. Add `oly/app/engine.hpp`, `oly/essentials2d/plugin.hpp` and `oly/shapes2d/geometry.hpp` to the includes. Run `./spur test -R '^shapes2d\.components'`: 2 cases pass.

- [ ] **Step 8: Docs.** In `shapes2d.md`, a "Functions" section with "Posing" (the four signatures, the scale rules, negative sizes assert, zero sizes valid, the rotation convention) and "Bounds". Extend the `CHANGELOG.md` entry.

- [ ] **Step 9: Format and commit**

```bash
./spur format plugins/shapes2d/native/include/oly/shapes2d/geometry.hpp plugins/shapes2d/native/tests/*.cpp
git add plugins/shapes2d docs CHANGELOG.md
git commit -m "feat(shapes2d): pose shapes in the world and compute their bounds"
```

---

### Task 3: `contains`

**Files:**
- Modify: `geometry.hpp`, `tests/geometry.cpp`, `docs/reference/plugins/shapes2d.md`, `CHANGELOG.md`

**Interfaces:**
- Produces, in `oly::shapes2d`: `constexpr bool contains(const WorldCircle&, float x, float y)`, `constexpr bool contains(const Aabb&, float x, float y)`, `bool contains(const Obb&, float x, float y)`, `bool contains(const WorldCapsule&, float x, float y)`.
- Produces, in `oly::shapes2d::detail` (Tasks 4–5 use them): `float pointSegmentDistanceSquared(float x, float y, float startX, float startY, float endX, float endY)`, and `void toObbLocal(const Obb&, float x, float y, float& localX, float& localY)` or an equivalent returning a local point struct (builder's choice, used the same way in Tasks 3 and 5).

- [ ] **Step 1: Write the failing tests** in `geometry.cpp`, one `TEST_CASE` per shape, each checking every point of its row:

| Shape | Inside | Border (contained) | Outside |
|---|---|---|---|
| `WorldCircle{0, 0, 2}` | `(1, 1)` | `(2, 0)`, `(0, -2)` | `(1.5f, 1.5f)` |
| `Aabb{-1, -2, 3, 4}` | `(0, 0)` | `(3, 4)`, `(-1, 0)` | `(3.5f, 0)` |
| `Obb{1, 1, 2, 1, 0, 1}` (exact quarter turn) | `(1, 2.5f)` | `(1, 3)`, `(2, 1)` | `(2.5f, 1)`, `(1, 3.5f)` |
| `WorldCapsule{-2, 0, 2, 0, 1}` | `(0, 0.5f)` | `(3, 0)`, `(0, 1)` | `(2.8f, 0.8f)` |
| degenerate (Review Focus 4): `WorldCircle{1, 1, 0}`, `WorldCapsule{1, 1, 1, 1, 0}`, `Obb{1, 1, 0, 0, 1, 0}` | — | `(1, 1)` | `(1, 1.5f)` |

And `static_assert(oly::shapes2d::contains(oly::shapes2d::Aabb{0.0f, 0.0f, 1.0f, 1.0f}, 1.0f, 0.5f));`.

- [ ] **Step 2: Run and see them fail**

Run: `./spur test -R '^shapes2d\.geometry'`
Expected: compile error, no `contains`.

- [ ] **Step 3: Implement.** Circle: squared distance `<=` squared radius. `Obb`: to local with the convention, then `|localX| <= halfWidth && |localY| <= halfHeight`. Capsule: `pointSegmentDistanceSquared <= radius²`, with `t = clamp(dot / lengthSquared, 0, 1)` and `t = 0` when `lengthSquared == 0`.

- [ ] **Step 4: Run and see them pass**

Run: `./spur test -R '^shapes2d\.geometry'`
Expected: all cases pass, 5 more than after Task 2.

- [ ] **Step 5: Docs** ("Point containment" under "Functions"; border points are contained) **and commit**

```bash
./spur format plugins/shapes2d/native/include/oly/shapes2d/geometry.hpp plugins/shapes2d/native/tests/geometry.cpp
git add plugins/shapes2d docs CHANGELOG.md
git commit -m "feat(shapes2d): test whether a world shape contains a point"
```

---

### Task 4: Distance-based overlaps (circle and capsule pairs)

**Files:**
- Create: `plugins/shapes2d/native/tests/overlap.cpp`
- Modify: `tests/CMakeLists.txt`, `geometry.hpp`, `docs/reference/plugins/shapes2d.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: `detail::pointSegmentDistanceSquared`, `detail` Obb-local transform (Task 3).
- Produces, in `oly::shapes2d`, each pair in both argument orders, the reversed one forwarding: `overlaps(WorldCircle, WorldCircle)` (`constexpr`), `overlaps(WorldCircle, Aabb)`, `overlaps(WorldCircle, Obb)`, `overlaps(WorldCircle, WorldCapsule)`, `overlaps(WorldCapsule, WorldCapsule)`; all take `const&` and return `bool`.
- Produces, in `detail` (Task 5 uses it): `float segmentSegmentDistanceSquared(float startX, float startY, float endX, float endY, float otherStartX, float otherStartY, float otherEndX, float otherEndY)`.

- [ ] **Step 1: Register** `oly_add_test(MODULE shapes2d NAME overlap SOURCES overlap.cpp)`.

- [ ] **Step 2: Write the failing tests.** A helper in the anonymous namespace, then one `TEST_CASE` per pair that calls it on each row:

```cpp
namespace {
  void checkOverlapInBothOrders(const auto& first, const auto& second, bool expected) {
    CHECK(oly::shapes2d::overlaps(first, second) == expected);
    CHECK(oly::shapes2d::overlaps(second, first) == expected);
  }
}
```

Each row is `checkOverlapInBothOrders(a, b, expected)`; `F` = separated, `T` = overlap.

| Pair, fixed `a` | separated | touching | overlapping | inside |
|---|---|---|---|---|
| circle–circle, `WorldCircle{0, 0, 1}` | `{3, 0, 1}` F | `{2, 0, 1}` T | `{1.5f, 0, 1}` T | `{0.25f, 0, 0.5f}` T |
| circle–aabb, `Aabb{-1, -1, 1, 1}` | `WorldCircle{3, 0, 1}` F; near the corner `{1.8f, 1.8f, 1}` F | `{2, 0, 1}` T; point at the corner `{1, 1, 0}` T | `{1.5f, 0, 1}` T | `{0, 0, 0.5f}` T; box inside `{0, 0, 5}` T |
| circle–obb, `Obb{0, 0, 2, 1, 0, 1}` | `WorldCircle{0, 3.5f, 1}` F | `{0, 3, 1}` T; `{2, 0, 1}` T | `{0, 2.5f, 1}` T | `{0, 0, 0.5f}` T |
| circle–capsule, `WorldCapsule{-2, 0, 2, 0, 1}` | `WorldCircle{0, 3, 1}` F | `{0, 2, 1}` T; at the end `{4, 0, 1}` T | `{3, 0.5f, 1}` T | `{0, 0, 0.5f}` T |
| capsule–capsule, `WorldCapsule{-2, 0, 2, 0, 1}` | parallel `{-2, 3, 2, 3, 1}` F; collinear `{4.5f, 0, 8, 0, 1}` F | parallel `{-2, 2, 2, 2, 1}` T; collinear end to end `{4, 0, 8, 0, 1}` T; zero length `{0, 1.5f, 0, 1.5f, 0.5f}` T | crossing `{0, -3, 0, 3, 0.5f}` T; collinear overlapping `{1, 0, 5, 0, 1}` T | `{-1, 0, 1, 0, 0.5f}` T |

`static_assert(oly::shapes2d::overlaps(oly::shapes2d::WorldCircle{0.0f, 0.0f, 1.0f}, oly::shapes2d::WorldCircle{2.0f, 0.0f, 1.0f}));`

- [ ] **Step 3: Run and see them fail**

Run: `./spur test -R '^shapes2d\.overlap'`
Expected: compile error, no `overlaps`.

- [ ] **Step 4: Implement.** All compare squared distance to the squared sum of radii with `<=`. Circle–aabb: clamp the center into the box. Circle–obb: center to local, then as circle–aabb against `±halfWidth`, `±halfHeight`. Circle–capsule: `pointSegmentDistanceSquared`. Capsule–capsule: `segmentSegmentDistanceSquared`, computed as 0 when the segments properly cross (opposite strict orientation signs on both), else the minimum of the four endpoint–segment distances. This form is chosen over the parametric closest-points formula because it needs no special case for parallel or zero-length segments (Review Focus 3); one comment says so.

- [ ] **Step 5: Run and see them pass**

Run: `./spur test -R '^shapes2d\.overlap'`
Expected: `shapes2d.overlap` passes, 5 cases.

- [ ] **Step 6: Docs** ("Overlap" under "Functions": the pairs so far, touching counts) **and commit**

```bash
./spur format plugins/shapes2d/native/include/oly/shapes2d/geometry.hpp plugins/shapes2d/native/tests/overlap.cpp
git add plugins/shapes2d docs CHANGELOG.md
git commit -m "feat(shapes2d): overlap tests for circles and capsules"
```

---

### Task 5: Box overlaps (AABB, OBB and capsule against boxes)

**Files:**
- Modify: `geometry.hpp`, `tests/overlap.cpp`, `docs/reference/plugins/shapes2d.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: `detail::segmentSegmentDistanceSquared` (Task 4), the `detail` Obb-local transform (Task 3), `checkOverlapInBothOrders`.
- Produces, in `oly::shapes2d`, both orders: `overlaps(Aabb, Aabb)` (`constexpr`), `overlaps(Aabb, Obb)`, `overlaps(Obb, Obb)`, `overlaps(WorldCapsule, Aabb)`, `overlaps(WorldCapsule, Obb)`. With Task 4, the 10 pairs are complete.

- [ ] **Step 1: Write the failing tests**, same form as Task 4. `Diagonal = std::numbers::sqrt2_v<float> / 2`.

| Pair, fixed `a` | separated | touching | overlapping | inside |
|---|---|---|---|---|
| aabb–aabb, `Aabb{0, 0, 2, 2}` | `{3, 0, 4, 2}` F | `{2, 0, 4, 2}` T | `{1, 1, 3, 3}` T | `{0.5f, 0.5f, 1, 1}` T |
| aabb–obb, `Aabb{-1, -1, 1, 1}` | `Obb{3, 0, 2, 1, 0, 1}` F; only on the obb's axis `Obb{2.2f, 2.2f, 1, 1, Diagonal, Diagonal}` F (Review Focus 1) | `Obb{2, 0, 2, 1, 0, 1}` T | `Obb{1.5f, 0, 2, 1, 0, 1}` T | `Obb{0, 0, 0.5f, 0.25f, 0, 1}` T |
| obb–obb, `Obb{0, 0, 1, 1, 1, 0}` | `Obb{3, 0, 2, 1, 0, 1}` F; only on the second box's axis `Obb{2.2f, 2.2f, 1, 1, Diagonal, Diagonal}` F (Review Focus 1) | `Obb{2, 0, 2, 1, 0, 1}` T | `Obb{1.5f, 0, 2, 1, 0, 1}` T; both rotated `Obb{1.5f, 1.5f, 1, 1, Diagonal, Diagonal}` T | `Obb{0, 0, 0.5f, 0.5f, 0, 1}` T |
| capsule–aabb, `Aabb{-1, -1, 1, 1}` | `WorldCapsule{3, -2, 3, 2, 1}` F; past the corner `{1.5f, 3, 3, 1.5f, 0.25f}` F | `{2, -2, 2, 2, 1}` T; point at the corner `{1, 1, 1, 1, 0}` T | `{1.5f, -2, 1.5f, 2, 1}` T; through, ends outside `{-3, 0, 3, 0, 0.25f}` T (Review Focus 2) | `{-0.5f, 0, 0.5f, 0, 0.25f}` T |
| capsule–obb, `Obb{0, 0, 2, 1, 0, 1}` | `WorldCapsule{3, -1, 3, 1, 1}` F | `{2, -1, 2, 1, 1}` T | `{1.5f, -1, 1.5f, 1, 1}` T; through, ends outside `{-3, 0, 3, 0, 0.25f}` T (Review Focus 2) | `{0, -1, 0, 1, 0.5f}` T |

The touching rows use the exact quarter turn (`cosine 0`, `sine 1`) so every product is exact; the `Diagonal` rows have a wide margin and test only separation.

- [ ] **Step 2: Run and see them fail**

Run: `./spur test -R '^shapes2d\.overlap'`
Expected: compile error, no `overlaps(Aabb, Aabb)`.

- [ ] **Step 3: Implement.** Aabb–aabb: interval overlap with `<=`. Obb–obb: separating axis test on the 4 axes (2 per box); on each axis `L`, separated when `|dot(centerDelta, L)| > radiusA + radiusB`, with `radius = halfWidth·|dot(axisX, L)| + halfHeight·|dot(axisY, L)|`. Aabb–obb: the `Aabb` as an `Obb` (center, half extents, `cosine 1`, `sine 0`), then obb–obb. Capsule–obb: the segment's ends to the box's local frame, then capsule–aabb in local space. Capsule–aabb: distance 0 when an end is inside the box; else the minimum of `segmentSegmentDistanceSquared` against the 4 box edges; overlap when `<= radius²`. This is exact: when the segment is outside the box, its distance to the box is its distance to the boundary.

- [ ] **Step 4: Run and see them pass**

Run: `./spur test -R '^shapes2d\.'`
Expected: every `shapes2d.*` test passes; `shapes2d.overlap` has 10 cases.

- [ ] **Step 5: Docs** (complete "Overlap": the 10 pairs, both orders, exact closed forms) **and commit**

```bash
./spur format plugins/shapes2d/native/include/oly/shapes2d/geometry.hpp plugins/shapes2d/native/tests/overlap.cpp
git add plugins/shapes2d docs CHANGELOG.md
git commit -m "feat(shapes2d): overlap tests for boxes and capsules against boxes"
```

---

### Task 6: Whole-branch check

No new code; the gate before review.

- [ ] **Step 1:** `./spur test` passes entirely (debug-asan; no other module broke from the CMake change).
- [ ] **Step 2:** `PRESET=release ./spur build` passes (asserts off: `OLY_ASSERT` arguments unused must not warn under `-Werror`).
- [ ] **Step 3:** `./spur games-test -R '^shapes2d\.'` passes (the web build configures the `INTERFACE` plugin and its suites run under WASM).
- [ ] **Step 4:** `./spur format-check $(git ls-files '*.cpp' '*.hpp')` passes.
- [ ] **Step 5:** Read `docs/reference/plugins/shapes2d.md` against `geometry.hpp`: every public signature appears, no `detail` function does.
