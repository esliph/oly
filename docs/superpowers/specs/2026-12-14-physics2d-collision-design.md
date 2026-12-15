# Oly — `physics2d` collision detection and contact events — design

Date: 2026-12-14. Written on `feature/plugins-improvements` at `580ebec`, after `shapes2d` landed. Outside the roadmap's
phases (`2026-11-24-aaa-roadmap-design.md`): the second step of the effort to improve the engine plugins, and the
consumer `2026-12-14-shapes2d-plugin-design.md` §5.6 announced. It owns no row of the roadmap's acceptance matrix.

Marking as in the roadmap: **[user decision]**, **[author decision]**, **[fact]**, **[inference]**, **[hypothesis]**.

## 1. Intent

Today `physics2d` only integrates `Body { velocityX, velocityY }` into `Position` **[fact]**
(`plugins/physics2d/native/src/plugin.cpp`). A game that needs to know which entities touch writes its own broadphase:
the Enxame keeps a spatial hash and loose radii (`hitRadius`, `separationRadius`) in `games/enxame/native/combat.cpp` and
`horde.cpp` **[fact]**.

This work gives `physics2d` collision detection and contact events, so any 2D game reuses it instead of writing
collision **[user decision]**. It reads the shapes of `shapes2d`. It reports contacts; it does not move anything in
response **[user decision]**.

## 2. Goals, non-goals, anti-goals

Goals:

- A `Collider` component that marks an entity as collidable, with a layer and a mask.
- A broadphase (uniform grid) and an exact narrowphase (`shapes2d::overlaps`) that find every pair of colliders that
  touch, each step.
- A `Contacts` resource: the pairs that touch now, ordered, readable by any system.
- Events `ContactBegan` and `ContactEnded`, emitted only when a pair starts or stops touching.
- A result that is the same on any thread count (roadmap row 3), and no allocation in a warm step.
- Reference docs, glossary rows and a `CHANGELOG.md` entry, since all of this is public API.

Non-goals:

- Collision response: impulses, mass, penetration resolution, restitution, friction. The next work.
- Triggers vs solids. With no response the difference has no effect; the response work adds it.
- Raycast, point and overlap queries by shape.
- Continuous collision (tunneling stays possible for fast bodies).
- Changing the Enxame to use it. Its hash and radii stay.
- Shapes in 3D, collision functions in TypeScript (web lags one phase).

Anti-goals (a failure even if it works):

- A result that depends on thread count, on entity spawn order or on hash iteration order.
- One event per touching pair per step (the flood that approach B below would cause).
- A cost that grows with the number of colliders squared in a scene of evenly spread colliders.
- A `switch` on shape kind per pair in the narrowphase's inner loop.

## 3. Constraints

- **[fact]** Plugin rules (`CLAUDE.md`, `docs/explanation/architecture/plugins.md`): `engine/` never depends on
  `plugins/`; a plugin includes only public headers of the modules and plugins it declares; `.oly` reaches `oly-schema`
  as an argument; no game names in `plugins/`.
- **[fact]** `physics2d` declares `DEPENDS ecs app PLUGINS essentials2d`
  (`plugins/physics2d/native/CMakeLists.txt`). It gains `shapes2d`.
- **[fact]** The `Physics` phase runs after `app::Update` and before `essentials2d::Propagation`
  (`plugins/physics2d/native/include/oly/physics2d/plugin.hpp`), so `WorldTransform` is one step old there. Collision
  needs the world transform after integration and propagation, so it cannot run in `Physics`.
- **[fact]** Events are trivially copyable, declared with `declareEvent`, emitted with `emit` and dispatched in the next
  round of the current step; a step has at most `maxEventRounds` (16) rounds (`engine.hpp`, `context.hpp`).
- **[fact]** Parallel queries split into blocks of `ParallelBlockRows` (1024) rows, independent of thread count, and
  append commands and events in block order (`docs/explanation/architecture/jobs.md`). This is how a result stays equal
  on any thread count.
- **[fact]** `shapes2d` has `pose`, `bounds` and `overlaps` for circle, AABB, OBB and capsule, one shape component per
  kind (`CircleShape`, `BoxShape`, `CapsuleShape`), and no system.
- Code style: `docs/reference/contributor/code-style.md`; public API changes update `docs/` and `CHANGELOG.md`
  following `docs/reference/contributor/docs-style.md`.

## 4. Approaches

All three read `shapes2d` for the exact test.

| | Approach | Gains | Pays |
|---|---|---|---|
| A | Uniform grid broadphase, a `Contacts` resource per step, `ContactBegan`/`ContactEnded` from the difference between this step's pairs and the last step's | events only on change; pairs sorted, so deterministic; a game may read the list with no event | keeps last step's pairs; needs a cell size (a default, adjustable) |
| B | Same grid, no state: one event per overlapping pair per step | simplest | two resting bodies emit 60 events per second; the game cannot tell when contact starts |
| C | Sort-and-sweep on X, `Contacts` as in A | no cell size; good with very different sizes | harder to measure and to parallelize; degrades when many colliders share an X |

**Chosen: A [user decision].** The Enxame has many colliders of similar size, the grid's case. `Contacts` is the API; the
broadphase behind it can change to C without changing a consumer. C would be reconsidered if measurement shows the grid
losing on scenes with very mixed sizes.

## 5. Design

### 5.1 Schema (`physics2d.oly`)

```
component Collider { layer: u32, mask: u32 }
resource ColliderSettings { cellSize: f32 }
event ContactBegan { first: entity, second: entity }
event ContactEnded { first: entity, second: entity }
```

Names, field types and whether a resource or event may be declared in a plugin `.oly` are a proposal the builder
checks against the schema grammar and the glossary **[author decision]**.

- A collider is an entity with `Collider` and exactly one of `CircleShape`, `BoxShape` or `CapsuleShape`. Two shape
  components on a collider, or none, is a contract violation (`OLY_ASSERT` naming the operation, the `Entity` and the
  type) **[author decision]**.
- A pair is tested when `(a.layer & b.mask) != 0 && (b.layer & a.mask) != 0` **[author decision]**: both must accept
  the other, so a one-sided mask cannot produce a half-reported contact.
- `first` and `second` are ordered by entity key, so a pair has one form **[author decision]**.
- `cellSize` has a default and a documented rule for picking it (about the size of the typical collider)
  **[author decision]**.

### 5.2 Phase and systems

A new phase `Collision` in the fixed step, after `essentials2d::Propagation` and before `app::UpdateAfter`
**[author decision]**. In order:

1. Gather: for each collider kind, a query `(WorldTransform, Collider, <Shape>)` poses the shape with `shapes2d::pose`
   and writes its entity, filter bits and world AABB into SoA arrays. One loop per kind, so no `switch` in a loop.
2. Broadphase: bin the AABBs into the grid by counting sort. A collider covers every cell its AABB touches; a pair is
   reported once, from the cell that holds the minimum corner of the two AABBs' intersection **[author decision]**.
3. Narrowphase: for each candidate pair passing the mask test, call the `shapes2d::overlaps` overload for the two
   world shapes. The kind pair is resolved once per candidate, outside any per-entity loop.
4. Contacts: sort the touching pairs by `(first, second)` into `Contacts`, then merge it with the previous list: a pair
   only in the new list emits `ContactBegan`, a pair only in the old list emits `ContactEnded`.

Events are dispatched in the next round of the same step, so a handler sees contacts of the step that just ran. An
entity destroyed while touching ends its contacts: its `ContactEnded` is emitted on the next `Collision`, and the
handler must not assume both entities are alive **[author decision]**; the docs say so.

### 5.3 Determinism and cost

- The result is the sorted list of pairs; nothing in it depends on grid iteration order, thread count or spawn order
  **[author decision]**. The gather step is a parallel query (blocks in block order); the narrowphase may be parallel
  by blocks of the candidate list if measurement shows it pays **[hypothesis]**.
- No allocation in a warm step: the arrays, the grid and the two pair lists are reused buffers kept in the plugin's
  state **[author decision]**.
- `World` hash determinism (roadmap row 3) is checked for a scene with colliders over 1 and 8 threads.

### 5.4 Tests

With the `add-test-case` skill, in `plugins/physics2d/native/tests/`:

- Touching, separated and overlapping pairs for each of the 6 kind pairs the grid can produce, through the engine.
- `ContactBegan` once when two bodies meet, nothing while they rest, `ContactEnded` once when they part.
- Layer and mask: an accepted pair, a pair refused by one side, a pair refused by both.
- A collider that spans many cells, and a pair reported once.
- A collider destroyed while touching.
- The same scene over 1 and 8 threads gives the same `Contacts`, events and `World` hash.
- A warm step allocates nothing.
- A death case for a collider with two shape components and for one with none.
- A benchmark of 100 000 colliders spread evenly, to report the cost per step and the speedup against testing every
  pair; the result goes in `docs/reference/benchmarks/` **[author decision]**.

### 5.5 Docs

- `docs/reference/plugins/physics2d.md`: the component, resource, events, phase, system and the rules of §5.1 and §5.2.
- `docs/reference/plugins/README.md` if its row text for `physics2d` changes; glossary rows for collider, contact,
  broadphase and narrowphase.
- `docs/explanation/architecture/plugins.md` only if it lists `physics2d`'s dependencies.
- `CHANGELOG.md`, `## Unreleased`.

### 5.6 Web

The TS client receives the generated types and the events like any plugin's. Detection runs in C++ on `web` too, since it
is a system **[author decision]**; nothing here is native only.

### 5.7 Calls settled after the builder check

All **[author decision]**:

- **Who reads what, and when.** The event handlers run in the event rounds right after `Collision`. `Contacts` is
  complete from `UpdateAfter` on; a system in `Update` reads the previous step's list. The docs say so.
- **Emission order.** One serial system does the merge of §5.2 item 4 and emits, so the events come in sorted pair order
  on any thread count. The gather step is the parallel one.
- **`Contacts` is not schema.** It is a C++ resource declared in `plugin.hpp` (a sorted vector is not a schema type).
  The plugin inserts it and a default `ColliderSettings` when it installs; a game may overwrite the settings. If
  `.oly` cannot declare the resource or the events as §5.1 writes them, the builder writes them in C++, and the TS
  client then does not see them.
- **Pair identity.** The key is `(index << 32) | generation`, as in `EntityHash`, so a recycled index is a different
  entity and a stale pair is never taken for a continuing contact. A destroyed entity's pair ends on the next
  `Collision`: a one-step lag, no destroy hook.
- **`Collision` phase.** It is a new public phase, like `Physics` and `Propagation`, installed by the plugin. A game
  that installs `physics2d` gets collision; with no `Collider` the systems find no rows and cost nothing.
- **Box.** A `BoxShape` is always posed as an `Obb` (`shapes2d::pose`). `shapes2d` already has `overlaps` for every
  pair of circle, AABB, OBB and capsule, so nothing is added there. The "6 kind pairs" of §5.4 are the unordered pairs of
  circle, box and capsule.
- **Grid bounds.** The grid is hashed, so there is no world extent. A collider whose AABB covers more than a fixed
  number of cells goes to a short "large" list tested against every collider instead of binned; a non-finite AABB is an
  `OLY_ASSERT`. The warm-step no-allocation test uses finite colliders under that limit.
- **Benchmark.** All-pairs is measured at 10 000 colliders and extrapolated as N², and says so. There is no pass target;
  the work reports the numbers, as the benchmark records of earlier phases do.

## 6. Left to the builder

- The grid layout (hashed cells or a bounded array), how the counting sort and the pair dedupe are written, and the
  initial capacity of the reused buffers.
- Whether `Contacts` exposes iteration only or also a lookup by entity.
- Whether the narrowphase is parallel in this work, decided by the benchmark.
- The spelling of names, and whether the schema grammar accepts what §5.1 proposes.
- The exact default of `cellSize`.
