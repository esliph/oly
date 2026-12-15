# physics2d collision detection and contact events Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `physics2d` finds every pair of colliders that touch each fixed step, keeps them in a sorted `Contacts` resource and emits `ContactBegan`/`ContactEnded` only when a pair starts or stops touching.

**Architecture:** A new phase `Collision` (after `essentials2d::Propagation`, before `app::UpdateAfter`) runs one system, `physics2d.detectContacts`. It gathers the posed shapes with three parallel queries into a SoA `ColliderSet`, finds candidate pairs with a hashed uniform grid (counting sort into buckets, one report cell per pair, a "large" list for huge colliders), tests them with `shapes2d::overlaps` in one loop per kind pair, sorts the touching pairs and merges them with the previous step's list to emit the events. All buffers live in a private World resource and are reused.

**Tech Stack:** C++20, the Oly ECS and `app::Engine`, `shapes2d`, doctest, Google Benchmark, `./spur` (Docker).

**Spec:** `docs/superpowers/specs/2026-12-14-physics2d-collision-design.md`

## Global Constraints

- Toolchain only through `./spur` from Git Bash; no compiler on the host.
- `engine/` never depends on `plugins/`; `physics2d` includes only public headers of `ecs`, `app`, `essentials2d`, `shapes2d`; no game names in `plugins/`.
- `plugins/physics2d/native/CMakeLists.txt` becomes `DEPENDS ecs app PLUGINS essentials2d shapes2d`.
- A collider is an entity with `Collider` and exactly one of `CircleShape`, `BoxShape`, `CapsuleShape`; two or none is an `OLY_ASSERT` naming the operation, the `Entity` and the type.
- A pair is tested only when `(a.layer & b.mask) != 0 && (b.layer & a.mask) != 0`.
- `first`/`second` are ordered by the entity key `(uint64_t(index) << 32) | generation`; the lower key is `first`.
- A `BoxShape` is always posed as an `Obb` (`shapes2d::pose`). No new function in `shapes2d`.
- No `switch` on shape kind per pair in the narrowphase's inner loop.
- No allocation in a warm step; the result does not depend on thread count, spawn order or grid iteration order.
- Code style: `docs/reference/contributor/code-style.md` and the `code-style` skill (blank lines, comments only for the why). `./spur format <files>` before each commit.
- New tests with the `add-test-case` skill. Public API changes update `docs/` and `CHANGELOG.md` `## Unreleased` (`docs/reference/contributor/docs-style.md`).
- Run one suite with `./spur test -R '^physics2d\.'` (debug-asan preset).

## Review Focus

1. Two colliders that touch exactly on a cell boundary (shared edge at `x = k * cellSize`): reported once, not zero, not twice. Test in Task 2.
2. A collider far from the origin (`x = 1e10`) whose cell coordinate does not fit in `int32_t`: still collides, through the large list, no UB. Test in Task 2.
3. Two colliders at the same position, or one with radius 0 inside another: reported. Test in Task 2.
4. A game changes `ColliderSettings::cellSize` between steps while a pair rests: no `ContactEnded`/`ContactBegan` for that pair. Test in Task 3.
5. `Collider` removed (or the entity destroyed) while touching: exactly one `ContactEnded` on the next `Collision`; a recycled index with a new generation that touches the same partner emits `ContactBegan`, never counts as the old contact. Test in Task 3.

---

### Task 1: Schema, `Collision` phase and the resources

**Files:**
- Modify: `plugins/physics2d/physics2d.oly`
- Modify: `plugins/physics2d/native/CMakeLists.txt`
- Modify: `plugins/physics2d/native/include/oly/physics2d/plugin.hpp`
- Modify: `plugins/physics2d/native/src/plugin.cpp`
- Create: `plugins/physics2d/native/src/contacts.cpp`
- Modify: `plugins/physics2d/native/tests/phases.cpp`
- Create: `plugins/physics2d/native/tests/support/collision_fixture.hpp`
- Create: `plugins/physics2d/native/tests/contacts.cpp`
- Modify: `plugins/physics2d/native/tests/CMakeLists.txt`

**Interfaces:**
- Produces (schema, `oly/physics2d/schema.generated.hpp`):
  ```
  component Collider { layer: u32, mask: u32 }
  resource ColliderSettings { cellSize: f32 }
  event ContactBegan { first: entity, second: entity }
  event ContactEnded { first: entity, second: entity }
  ```
- Produces (`plugin.hpp`):
  ```cpp
  struct Collision {};

  inline constexpr float DefaultCellSize = 32.0f;

  struct ContactPair {
    ecs::Entity first;
    ecs::Entity second;

    friend bool operator==(const ContactPair&, const ContactPair&) = default;
  };

  namespace detail {
    class ContactsAccess;
  }

  class Contacts {
   private:
    friend class detail::ContactsAccess;

    std::vector<ContactPair> pairs_;

   public:
    // Sorted by (first, second) entity key. Complete from app::UpdateAfter on; a system in app::Update sees the previous step's.
    std::span<const ContactPair> pairs() const noexcept;
    // Either order of the two entities. Binary search.
    bool touching(ecs::Entity first, ecs::Entity second) const noexcept;
  };
  ```
- Produces (`tests/support/collision_fixture.hpp`):
  ```cpp
  inline constexpr oly::physics2d::Collider AcceptAll{UINT32_MAX, UINT32_MAX};

  struct CollisionFixture {
    oly::ecs::World world;
    oly::app::Engine engine;
    std::vector<oly::physics2d::ContactBegan> began;   // every event the handlers saw, in dispatch order
    std::vector<oly::physics2d::ContactEnded> ended;

    explicit CollisionFixture(uint32_t threadCount = 1);
    oly::ecs::Entity spawnCircle(float x, float y, float radius, oly::physics2d::Collider collider = AcceptAll);
    oly::ecs::Entity spawnBox(float x, float y, float halfWidth, float halfHeight, float angle = 0.0f, oly::physics2d::Collider collider = AcceptAll);
    oly::ecs::Entity spawnCapsule(float x, float y, float halfLength, float radius, float angle = 0.0f, oly::physics2d::Collider collider = AcceptAll);
    void step(uint32_t count = 1);
    const oly::physics2d::Contacts& contacts();
  };
  ```
  The constructor declares `ContactBegan` and `ContactEnded` (in a test there is no `setUpGame`, so `declareSchema` does not run), registers two handlers that append to `began`/`ended`, installs `essentials2d` and `physics2d` and runs `frame(0.0)`. Each spawn adds `Position`, `Rotation{angle}`, the shape component and the `Collider`. `step` advances the fixed step like `integration.cpp`'s `Fixture`. The `Engine` is built with an `EngineConfig` whose `threadCount` is the argument (Task 4 runs 1 and 8).

- [ ] **Step 1: Write the failing tests**

In `tests/phases.cpp`, `expectedPhases` gains `"oly::physics2d::Collision"` between `"oly::essentials2d::Propagation"` and `"oly::app::UpdateAfter"`.

In `tests/contacts.cpp`:

```cpp
TEST_CASE("the plugin inserts the default settings and an empty Contacts") {
  CollisionFixture fixture;

  fixture.step();

  CHECK(fixture.world.resource<oly::physics2d::ColliderSettings>().cellSize == oly::physics2d::DefaultCellSize);
  CHECK(fixture.contacts().pairs().empty());
  CHECK_INVARIANTS(fixture.world);
}
```

Register `contacts.cpp` with `oly_add_test(MODULE physics2d NAME contacts SOURCES contacts.cpp SUPPORT engine/runtime/ecs/tests/support)`.

- [ ] **Step 2: Run to verify they fail**

Run: `./spur test -R '^physics2d\.'`
Expected: build error (`Collision`, `ColliderSettings`, `Contacts` unknown).

- [ ] **Step 3: Implement**

- The schema lines above in `physics2d.oly`; `PLUGINS essentials2d shapes2d` in CMake.
- `Plugin::install`: `addPhase<Collision>(app::FixedStep{}).after<essentials2d::Propagation>().before<app::UpdateAfter>()`, then `world().insertResource(ColliderSettings{DefaultCellSize})` and `insertResource(Contacts{})`. The events are not declared here: the game's `declareSchema` declares them.
- `Contacts::pairs` and `Contacts::touching` in `src/contacts.cpp`. `touching` orders its two arguments by entity key and binary-searches `pairs_`.
- Update the header comment of `Plugin` to say it also installs `Collision`.
- `DefaultCellSize = 32` because a typical 2D sprite is 16–64 units wide; the rule in the docs (Task 6) is "about the size of the typical collider".

- [ ] **Step 4: Run to verify they pass**

Run: `./spur test -R '^physics2d\.'`
Expected: all `physics2d.*` tests PASS.

- [ ] **Step 5: Commit**

```bash
./spur format plugins/physics2d/native/include/oly/physics2d/plugin.hpp plugins/physics2d/native/src/*.cpp plugins/physics2d/native/tests/*.cpp plugins/physics2d/native/tests/support/*.hpp
git add plugins/physics2d
git commit -m "feat(physics2d): Collider schema, Collision phase and Contacts resource"
```

---

### Task 2: Detection: gather, grid, narrowphase, `Contacts`

**Files:**
- Create: `plugins/physics2d/native/src/collider_set.hpp` (the SoA of one step's colliders and the entity key)
- Create: `plugins/physics2d/native/src/broadphase.hpp`, `src/broadphase.cpp` (the hashed grid)
- Create: `plugins/physics2d/native/src/narrowphase.hpp`, `src/narrowphase.cpp` (the per-kind-pair loops)
- Create: `plugins/physics2d/native/src/detection.hpp` (the private scratch resource and `detail::ContactsAccess`)
- Modify: `plugins/physics2d/native/src/plugin.cpp` (the system and its gather)
- Modify: `plugins/physics2d/native/tests/contacts.cpp`
- Create: `plugins/physics2d/native/tests/contract_death.cpp`
- Modify: `plugins/physics2d/native/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 1's schema, `Contacts`, `ContactPair`, `CollisionFixture`; `shapes2d::pose`, `shapes2d::bounds`, `shapes2d::overlaps`.
- Produces (private, `src/`):
  ```cpp
  // collider_set.hpp
  constexpr uint64_t entityKey(ecs::Entity entity) noexcept;   // (uint64_t(index) << 32) | generation

  enum class ShapeKind : uint8_t { Circle, Box, Capsule };

  // One collider per index, in gather order. shapeIndices[i] indexes circles, boxes or capsules by kinds[i].
  struct ColliderSet {
    std::vector<ecs::Entity> entities;
    std::vector<uint32_t> layers;
    std::vector<uint32_t> masks;
    std::vector<float> minX, minY, maxX, maxY;
    std::vector<ShapeKind> kinds;
    std::vector<uint32_t> shapeIndices;
    std::vector<shapes2d::WorldCircle> circles;
    std::vector<shapes2d::Obb> boxes;
    std::vector<shapes2d::WorldCapsule> capsules;

    void clear() noexcept;   // keeps capacity
    uint32_t size() const noexcept;
    void add(ecs::Entity entity, const Collider& collider, const shapes2d::WorldCircle& shape);  // and the Obb, WorldCapsule overloads
  };

  // broadphase.hpp
  inline constexpr uint32_t KindPairCount = 6;
  inline constexpr uint32_t MaxCellsPerCollider = 64;

  struct CandidatePair {
    uint32_t first;   // collider index whose kind is <= the other's
    uint32_t second;
  };

  // byKindPair[kindPairIndex(a, b)]: (circle, circle), (circle, box), (circle, capsule), (box, box), (box, capsule), (capsule, capsule).
  struct CandidateLists {
    std::array<std::vector<CandidatePair>, KindPairCount> byKindPair;

    void clear() noexcept;
  };

  constexpr uint32_t kindPairIndex(ShapeKind first, ShapeKind second) noexcept;   // table lookup, first <= second

  class UniformGrid {
   public:
    // Every unordered pair whose AABBs touch (inclusive) and whose masks accept each other, once. cellSize > 0 and finite.
    void findCandidates(const ColliderSet& colliders, float cellSize, CandidateLists& candidates);
  };

  // narrowphase.hpp
  // Appends each candidate that shapes2d::overlaps accepts, first/second ordered by entity key, unsorted.
  void collectTouching(const ColliderSet& colliders, const CandidateLists& candidates, std::vector<ContactPair>& touching);

  // detection.hpp
  struct DetectionScratch {
    ColliderSet colliders;
    UniformGrid grid;
    CandidateLists candidates;
    std::vector<ContactPair> touching;
  };

  class ContactsAccess {
   public:
    static std::vector<ContactPair>& pairs(Contacts& contacts) noexcept;
  };
  ```
- Produces (public): the system `physics2d.detectContacts` in `Collision`; after it runs, `Contacts::pairs()` holds this step's touching pairs, sorted.

- [ ] **Step 1: Write the failing tests** (`tests/contacts.cpp`)

One test per behavior; each follows Arrange/Act/Assert and ends with `CHECK_INVARIANTS(fixture.world)`.

```cpp
TEST_CASE("each kind pair is reported when touching, overlapping or separated") {
  // A table of 6 kind pairs x 3 distances, run as SUBCASEs. Positions on the X axis, angle 0:
  // circle r=1, box half 1x1, capsule halfLength=1 radius=1 (spans x in [-2, 2]).
  // touching: the gap is 0; overlapping: the gap is -0.5; separated: the gap is +0.5.
  // CHECK(fixture.contacts().touching(a, b) == expected) with expected true, true, false.
}

TEST_CASE("a rotated box is tested as an oriented box") {
  CollisionFixture fixture;
  const oly::ecs::Entity box = fixture.spawnBox(0.0f, 0.0f, 2.0f, 0.1f, std::numbers::pi_v<float> / 4);
  const oly::ecs::Entity circle = fixture.spawnCircle(1.0f, -1.0f, 0.1f);

  fixture.step();

  CHECK_FALSE(fixture.contacts().touching(box, circle));   // inside the AABB of the box, outside the OBB
  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("pairs are sorted by entity key, the lower key first") {
  // Spawn 4 overlapping circles at the origin: 6 pairs. CHECK pairs().size() == 6, each first's key < second's key,
  // and the list is strictly increasing by (first key, second key).
}

TEST_CASE("a pair is tested only when both masks accept the other's layer") {
  // SUBCASE accepted: a{layer 1, mask 2}, b{layer 2, mask 1}   -> touching
  // SUBCASE refused by one side: a{1, 2}, b{2, 4}              -> not touching
  // SUBCASE refused by both: a{1, 4}, b{2, 8}                  -> not touching
}

TEST_CASE("a collider over many cells is reported once with each neighbor") {
  // cellSize 1 (set fixture.world.resource<ColliderSettings>().cellSize before stepping); a box half 3x3 at the origin
  // (36 cells) and a circle r=0.5 at (2.5, 2.5). CHECK pairs().size() == 1.
}

TEST_CASE("a collider over more than MaxCellsPerCollider cells goes through the large list") {
  // cellSize 1; a box half 20x20 (1600 cells) at the origin; circles at (-19, 0), (19, 19) and (30, 0).
  // CHECK touching for the first two, not the third, and pairs().size() == 2.
}

TEST_CASE("two colliders touching on a cell boundary are reported once") {
  // cellSize 1; box half 0.5 at (0.5, 0.5) and box half 0.5 at (1.5, 0.5): shared edge x = 1. pairs().size() == 1.
}

TEST_CASE("a collider far from the origin still collides") {
  // Two circles r=1 at (1e10, 0) and (1e10, 0): touching, pairs().size() == 1.
}

TEST_CASE("colliders at the same position and a zero radius are reported") {
  // circle r=2 at the origin and circle r=0 at (0.5, 0): touching.
}

TEST_CASE("an entity with a shape and no Collider is not a collider") {
  // spawn CircleShape + Position only, next to a collider: pairs().empty().
}
```

In `tests/contract_death.cpp` (copy the protocol of `plugins/shapes2d/native/tests/contract_death.cpp`; each case builds an Engine with the plugin, spawns, and runs two frames):

| Case | Setup | Required substrings |
|---|---|---|
| `collider_two_shapes` | `Collider` + `CircleShape` + `BoxShape` + `Position` | `detectContacts`, `e=`, `physics2d::Collider` |
| `collider_no_shape` | `Collider` + `Position` | `detectContacts`, `e=`, `physics2d::Collider` |
| `collider_non_finite_bounds` | circle at `x = NaN` | `detectContacts`, `e=`, `not finite` |
| `cell_size_not_positive` | `cellSize = 0` | `detectContacts`, `ColliderSettings`, `cellSize` |

Register with `oly_add_contract_death(MODULE physics2d SOURCE contract_death.cpp CASES collider_two_shapes collider_no_shape collider_non_finite_bounds cell_size_not_positive)` (the death target needs the ecs test support only if the fixture header is used; otherwise none).

- [ ] **Step 2: Run to verify they fail**

Run: `./spur test -R '^physics2d\.'`
Expected: the new `contacts` cases FAIL (`pairs()` empty), the death cases FAIL (no assert fires).

- [ ] **Step 3: Implement `ColliderSet` and the gather in `plugin.cpp`**

`detectContacts` takes:
`Query<const WorldTransform, const Collider, const CircleShape>`, the same with `BoxShape` and with `CapsuleShape`; `Query<const Collider, With<CircleShape, BoxShape>>`, `With<CircleShape, CapsuleShape>`, `With<BoxShape, CapsuleShape>`, `Query<const Collider, Without<CircleShape, BoxShape, CapsuleShape>>` (check in `ecs/query.hpp` that `Without<Us...>` excludes a row with any of `Us`); `Res<const ColliderSettings>`, `Res<Contacts>`, `Res<DetectionScratch>`, `Events<ContactBegan>`, `Events<ContactEnded>`. 14 parameters, under `MaxSystemParameters` (16).

- The four validation queries: when `matchedCount() > 0`, take the first row's entity and `OLY_ASSERT(false, "detectContacts e=%u:%u: physics2d::Collider needs exactly one of CircleShape, BoxShape, CapsuleShape", ...)`.
- `cellSize` not finite or `<= 0`: `OLY_ASSERT` with `ColliderSettings` and `cellSize` in the message.
- Gather: one `eachParallel<GatheredCollider<WorldShape>>` per kind; each row poses with `shapes2d::pose`, computes `shapes2d::bounds` and outputs `{entity, layer, mask, shape, bounds}`. Then serially, in block order, `colliders.add(...)`. A bound that is not finite: `OLY_ASSERT` with the entity and `not finite`. The parallel gather is where the trigonometry is; the copy is linear.
- `DetectionScratch` is inserted by `Plugin::install` next to `Contacts`.

- [ ] **Step 4: Implement `UniformGrid::findCandidates` in `src/broadphase.cpp`**

The signature does not fix the algorithm; use this one:

1. For each collider `i`: `cellMinX = floor(minX / cellSize)` (and Y, and the max corner), computed in `double`. When any of the four is outside `[-2^30, 2^30]`, or `(cellMaxX - cellMinX + 1) * (cellMaxY - cellMinY + 1) > MaxCellsPerCollider`, push `i` to the large list. Otherwise push one entry `{cellX, cellY, i}` per covered cell.
2. Bucket count: the next power of two `>= 2 * entries`, at least 64. Hash `(cellX, cellY)` to a bucket (a multiply-xor of the two `int32_t`, masked). Counting sort: count per bucket, exclusive prefix sum, scatter. All arrays are members, resized only when they grow.
3. For each bucket, each pair of entries `p < q` with the same `(cellX, cellY)` (a bucket can mix cells): skip unless the AABBs touch (inclusive) and the masks accept; compute the intersection's minimum corner `(max(minX), max(minY))`, its cell with the same `floor`; report only when that cell is this entry's cell. Each touching pair then has exactly one report cell, which both colliders cover.
4. For each large collider `L` and every collider `j != L`: skip when `j` is also large and `j < L`; AABB and mask test; report.
5. Report: order the two indices so the lower `ShapeKind` is `first` (ties keep the lower index first), push to `byKindPair[kindPairIndex(...)]`.

Why the min-corner rule: it dedupes without a hash set of seen pairs, so the grid needs no per-pair memory and no ordering among cells.

- [ ] **Step 5: Implement `collectTouching` in `src/narrowphase.cpp`**

A function template `collectKindPair<FirstShape, SecondShape>(std::span<const FirstShape>, std::span<const SecondShape>, std::span<const CandidatePair>, const ColliderSet&, std::vector<ContactPair>&)`, instantiated 6 times, one loop each, calling the `shapes2d::overlaps` overload. `collectTouching` calls the six in order. Each `ContactPair` puts the lower `entityKey` first.

- [ ] **Step 6: Finish `detectContacts`**

`collectTouching` into `scratch.touching` (cleared first), sort it by `(entityKey(first), entityKey(second))`, then `std::swap` it with `ContactsAccess::pairs(contacts)`. (Task 3 inserts the merge before the swap.)

Register: `engine.addSystem<&detectContacts>(Collision{}, "physics2d.detectContacts")`.

- [ ] **Step 7: Run to verify they pass**

Run: `./spur test -R '^physics2d\.'`
Expected: all PASS, including the four `physics2d.contract_death.*` cases.

- [ ] **Step 8: Commit**

```bash
./spur format plugins/physics2d/native/src/*.cpp plugins/physics2d/native/src/*.hpp plugins/physics2d/native/tests/*.cpp
git add plugins/physics2d
git commit -m "feat(physics2d): detect touching colliders with a uniform grid"
```

---

### Task 3: `ContactBegan` and `ContactEnded`

**Files:**
- Modify: `plugins/physics2d/native/src/contacts.cpp`, `src/detection.hpp`, `src/plugin.cpp`
- Create: `plugins/physics2d/native/tests/events.cpp`
- Modify: `plugins/physics2d/native/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 2's `DetectionScratch`, `ContactsAccess`, `entityKey`; `CollisionFixture::began`/`ended`.
- Produces (private, `detection.hpp`):
  ```cpp
  // Both sorted by (first, second) key. Linear merge: a pair only in current emits ContactBegan, only in previous ContactEnded.
  void emitChanges(std::span<const ContactPair> previous, std::span<const ContactPair> current, app::Events<ContactBegan>& began, app::Events<ContactEnded>& ended);
  ```

- [ ] **Step 1: Write the failing tests** (`tests/events.cpp`)

A moving pair uses `Body`: circle r=1 at (-2.5, 0) with `Body{60, 0}` and a static circle r=1 at (0, 0), fixed step 1/60, so it moves 1 unit per step and the first step leaves an overlap of 0.5 (no float tie at gap 0).

```cpp
TEST_CASE("ContactBegan once when two bodies meet, nothing while they rest") {
  // step 1: overlap 0.5 after the move -> began.size() == 1, ended.empty(), began[0] == {lower key, higher key}.
  // then set the Body to {0, 0}; step 10 more -> began.size() == 1, ended.empty().
}

TEST_CASE("ContactEnded once when they part") {
  // start overlapping, step 1 (began 1); set Body {-600, 0}; step 1 -> ended.size() == 1; step 5 more -> ended.size() == 1.
}

TEST_CASE("a collider destroyed while touching ends its contact on the next step") {
  // two overlapping circles; step; world.destroy(second); step ->
  // ended.size() == 1, ended[0] names the destroyed entity, and world.isAlive(that entity) is false.
}

TEST_CASE("removing the Collider while touching ends the contact") {
  // world.remove<Collider>(second) instead of destroy -> ended.size() == 1, contacts().pairs().empty().
}

TEST_CASE("a recycled index is a new contact, not the old one") {
  // a, b overlap; step; destroy b; spawn c at b's place in the same gap between steps (reuses b's index, new generation);
  // step -> ended.size() == 1 naming b, began.size() == 2, the second naming c.
  // CHECK(c.index == b.index) and CHECK(c.generation != b.generation) as the test's precondition.
}

TEST_CASE("changing the cell size while a pair rests emits nothing") {
  // overlapping pair; step; world.resource<ColliderSettings>().cellSize = 0.25f; step 3 -> began.size() == 1, ended.empty().
}

TEST_CASE("a handler sees the contacts of the step that just ran") {
  // a handler for ContactBegan reads world.resource<Contacts>() and records touching(first, second); CHECK it was true.
}
```

- [ ] **Step 2: Run to verify they fail**

Run: `./spur test -R '^physics2d\.events'`
Expected: FAIL (`began` and `ended` stay empty).

- [ ] **Step 3: Implement `emitChanges` and call it**

In `detectContacts`, after sorting `scratch.touching` and before the swap: `emitChanges(contacts.pairs(), scratch.touching, began, ended)`. One serial call, so the events come in sorted pair order on any thread count.

- [ ] **Step 4: Run to verify they pass**

Run: `./spur test -R '^physics2d\.'`
Expected: all PASS.

- [ ] **Step 5: Commit**

```bash
./spur format plugins/physics2d/native/src/*.cpp plugins/physics2d/native/src/*.hpp plugins/physics2d/native/tests/events.cpp
git add plugins/physics2d
git commit -m "feat(physics2d): emit ContactBegan and ContactEnded on change"
```

---

### Task 4: Determinism and no allocation

**Files:**
- Create: `plugins/physics2d/native/tests/determinism.cpp`
- Modify: `plugins/physics2d/native/tests/CMakeLists.txt`
- Modify (only if a test fails): `plugins/physics2d/native/src/*`

**Interfaces:**
- Consumes: `CollisionFixture(threadCount)` (Task 1 builds the `Engine` with `EngineConfig::threadCount`), `allocationCount()` from `engine/runtime/ecs/tests/support/alloc_counter.hpp`.

- [ ] **Step 1: Write the tests** (`tests/determinism.cpp`)

The scene: 5000 colliders from a fixed-seed generator (`std::mt19937` with seed 7 and integer draws converted by the test itself, not `std::uniform_real_distribution`, whose output is not portable), one third of each kind, positions in a 400×400 square, sizes 1–4, random `Body` velocities in `[-60, 60]`. More than `ParallelBlockRows` rows per kind, so the gather runs several blocks.

```cpp
TEST_CASE("contacts and events do not depend on the thread count") {
  // run the scene 30 steps on 1 and on 8 threads; per step, fold every Contacts pair and every event
  // (type, first, second, in dispatch order) into an FNV-1a hash, as engine/runtime/app/tests/parallel_schedule.cpp does,
  // together with each collider's Position.
  // CHECK(hashOn8 == hashOn1) and CHECK(contactCountOn1 > 0).
}

TEST_CASE("contacts do not depend on the spawn order") {
  // spawn the scene in generator order and in reverse order, with a Label{u32} test component;
  // after 1 step, map each pair to (label of first, label of second) with the smaller label first, sort.
  // CHECK(the two sorted label lists are equal).
}

TEST_CASE("a warm step allocates nothing") {
  // for 1 and 8 threads: the scene with velocities 0 (resting contacts, no events after the first step);
  // a test system in app::Update records allocationCount(), one in app::UpdateAfter stores the difference;
  // step 10 to warm, then 10 more and CHECK every difference == 0.
}
```

- [ ] **Step 2: Run**

Run: `./spur test -R '^physics2d\.determinism'`
Expected: PASS. A failure is a real defect of Tasks 2–3: fix it in `src/` (typical causes: a buffer cleared with `shrink_to_fit` or rebuilt instead of `clear()`, a sort that is not total on equal keys), then rerun.

- [ ] **Step 3: Run under ThreadSanitizer**

Run: `./spur tsan-test -R '^physics2d\.'`
Expected: PASS, no report.

- [ ] **Step 4: Commit**

```bash
./spur format plugins/physics2d/native/tests/determinism.cpp
git add plugins/physics2d
git commit -m "test(physics2d): contacts are deterministic and a warm step allocates nothing"
```

---

### Task 5: Benchmark

**Files:**
- Create: `plugins/physics2d/native/bench/CMakeLists.txt`, `plugins/physics2d/native/bench/contacts.cpp`
- Modify: `plugins/physics2d/native/CMakeLists.txt` (`if(OLY_BUILD_BENCH) add_subdirectory(bench) endif()`)
- Create: `docs/reference/benchmarks/physics2d/README.md`, `docs/reference/benchmarks/physics2d/contacts.json`
- Modify: `docs/reference/benchmarks/README.md` (the "Where the results live" table), `docs/how-to/contributor/run-benchmarks.md` (the list of executables)

**Interfaces:**
- Consumes: the plugin; the `Scene` pattern of `plugins/essentials2d/native/bench/propagation.cpp`.

- [ ] **Step 1: Write the benchmarks** (`oly_add_bench(MODULE physics2d NAME contacts SOURCES contacts.cpp)`)

- `BM_StepWithColliders/N/threads`: N circles r=2 on a square lattice of spacing 3 (each touches no one; a jitter of ±1.5 from a fixed seed makes about 2 contacts per collider), `Engine` with that thread count, one fixed step per iteration. Args: N ∈ {1000, 10000, 100000}, threads ∈ {1, 8}.
- `BM_StepWithoutColliders/N/threads`: the same entities without `Collider`, so the difference is the cost of `Collision`.
- `BM_AllPairs/N`: the posed `WorldCircle`s in a vector, every pair through `shapes2d::overlaps`. N ∈ {1000, 10000}; 100 000 is extrapolated as N², and the record says so.
- Counter `per_collider` as in `propagation.cpp`.

- [ ] **Step 2: Build and run in release**

```bash
PRESET=release ./spur build
./spur dev ./build/release/bench/physics2d_bench_contacts --benchmark_repetitions=5 --benchmark_report_aggregates_only=true --benchmark_out=docs/reference/benchmarks/physics2d/contacts.json
```

Expected: the JSON file exists, with 14 benchmarks' medians.

- [ ] **Step 3: Write the record**

`docs/reference/benchmarks/physics2d/README.md`, in the form of `docs/reference/benchmarks/enxame/README.md`: commit, machine, threads; the collision cost per step (with minus without) at each N; the speedup against all-pairs at 10 000 (measured) and at 100 000 (all-pairs extrapolated ×100); no pass target. If the 8-thread gain is under 10 %, write it: Task 2 kept the narrowphase serial, and the spec's §6 leaves the parallel narrowphase to this measurement.

- [ ] **Step 4: Commit**

```bash
./spur format plugins/physics2d/native/bench/contacts.cpp
git add plugins/physics2d/native docs/reference/benchmarks docs/how-to/contributor/run-benchmarks.md
git commit -m "bench(physics2d): cost of contact detection against all pairs"
```

---

### Task 6: Reference docs, glossary, changelog

**Files:**
- Modify: `docs/reference/plugins/physics2d.md`
- Modify: `docs/reference/plugins/README.md` (the `physics2d` row)
- Modify: `docs/explanation/architecture/plugins.md` (the phase table row for `Collision`; the `## physics2d` paragraph, which says collision is not built, and the dependency on `shapes2d`)
- Modify: `docs/reference/glossary.md`
- Modify: `CHANGELOG.md`

**Interfaces:**
- Consumes: every public name of Tasks 1–3 and the numbers of Task 5.

- [ ] **Step 1: `physics2d.md`**

Following `docs/reference/contributor/docs-style.md` and the page's current sections:
- Turn it on: it now brings `shapes2d` too.
- Components: `Collider` (layer, mask, the two-sided rule, exactly one shape, an entity without `Position` has no `WorldTransform` and is not gathered).
- Resources: `ColliderSettings` (`cellSize`, default `32`, the rule "about the size of the typical collider", a game overwrites it with `world.resource<ColliderSettings>()`, must be finite and `> 0`); `Contacts` (C++ only, sorted, `pairs()`, `touching()`, complete from `UpdateAfter` on, a system in `Update` reads the previous step's).
- Events: `ContactBegan`, `ContactEnded` (ordered by entity key; dispatched in the rounds right after `Collision`; a `ContactEnded` may name a dead entity; a recycled index is a new contact).
- Phases: `Collision`, after `Propagation`, before `UpdateAfter`.
- Systems: `physics2d.detectContacts`.
- Limits: no response, no continuous collision (tunneling), colliders larger than `MaxCellsPerCollider` cells are tested against all, a link to the benchmark record.
- In TypeScript: the generated `Collider`, `ColliderSettings` and the two events; `Contacts` is not visible.

- [ ] **Step 2: Glossary rows**

In the `physics2d` table: collider (`oly::physics2d::Collider`), contact (`oly::physics2d::ContactPair`, `Contacts`, `ContactBegan`, `ContactEnded`), broadphase and narrowphase (the internal steps of `physics2d.detectContacts`, no public name), and the phase `Collision`.

- [ ] **Step 3: `CHANGELOG.md`, `## Unreleased`**

- Breaking: `physics2d` adds the phase `Collision` (a game with `physics2d` lists one more flush entry) and depends on `shapes2d`.
- Added: `Collider`, `ColliderSettings`, `Contacts`, `ContactBegan`, `ContactEnded`, each linking to its section of `physics2d.md`.

- [ ] **Step 4: Check the whole build**

```bash
./spur test
./spur native-games-test
./spur ts
```

Expected: all PASS; `./spur ts` generates `physics2d.generated.ts` with `Collider`, `ColliderSettings`, `ContactBegan`, `ContactEnded`.

- [ ] **Step 5: Commit**

```bash
git add docs CHANGELOG.md
git commit -m "docs(physics2d): collision detection and contact events"
```
