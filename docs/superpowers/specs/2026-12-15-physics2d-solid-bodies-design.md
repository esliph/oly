# Oly — `physics2d` solid bodies — design

Date: 2026-12-15. Written on `feature/plugins-improvements` at `de6c236`, after the raycast and spatial queries of
`2026-12-14-physics2d-spatial-queries-design.md` landed. Outside the roadmap's phases
(`2026-11-24-aaa-roadmap-design.md`): the fourth step of the effort to improve the engine plugins, and the response that
`2026-12-14-physics2d-collision-design.md` §2 left as "the next work". It owns no row of the acceptance matrix.

Marking as in the roadmap: **[user decision]**, **[author decision]**, **[fact]**, **[inference]**, **[hypothesis]**.

## 1. Intent

`physics2d` finds the colliders that touch and reports them, but moves nothing, so bodies pass through each other
**[fact]** (`docs/reference/plugins/physics2d.md`, "Limits"). Each game has to write its own separation.

This work makes colliders solid: a character stops at a wall, slides along it, and two bodies do not stay on top of each
other **[user decision]**. It covers top-down games and the base of a platformer, at a cost low enough for many bodies.

## 2. Goals, non-goals, anti-goals

Goals:

- In `shapes2d`: a penetration test for each pair of world shapes `physics2d` uses, giving the depth and the normal. Pure
  geometry, no ECS.
- In `physics2d`: after detection, in the same step, overlapping solid colliders are separated and the velocity that
  drives them together is removed.
- A `Sensor` tag: the collider reports contacts and blocks nothing.
- From `app::UpdateAfter` on, `Position` and `WorldTransform` (children included) hold the corrected state.
- A result that is the same on any thread count, and no allocation in a warm step.
- A benchmark, reference docs, glossary rows and `CHANGELOG.md`.

Non-goals **[user decision]** for the first line, **[author decision]** for the rest:

- Mass, friction, restitution, angular velocity, torque, joints, stable stacks: a full rigid-body solver.
- Continuous collision. A body that moves more than a wall's thickness in one step can still cross it.
- Pushing a collider that has a `Parent`; compound bodies.
- Gravity, a character controller, "is grounded", one-way platforms, carrying a rider on a moving platform.
- Changing the Enxame. It has no `Collider`.
- Making detection itself parallel.

Anti-goals (a failure even if it works):

- A body at rest that alternates `ContactBegan` and `ContactEnded`.
- A body that snags on the seam between two aligned tiles while it slides over them.
- A crowd that keeps a body inside a wall. One step inside is accepted when the body was not touching the wall at
  detection (§5.3) **[user decision]**.
- A system in `UpdateAfter`, or a drawn frame, that reads the `Position` or `WorldTransform` of a body before its
  correction. `ColliderIndex` is the accepted exception (§5.6).
- A transform that nothing changed being recomputed every step.
- A result that depends on thread count or on hash iteration order.

## 3. Constraints

- **[fact]** Plugin rules (`CLAUDE.md`, `docs/explanation/architecture/plugins.md`).
- **[fact]** `Position` is local and `WorldTransform` is derived in `essentials2d::Propagation`, which runs before
  `Collision` (`plugins/physics2d/native/src/plugin.cpp`). A `Position` changed in `Collision` would reach
  `WorldTransform` only in the next step.
- **[fact]** `propagateTransforms` filters on `Changed<WorldTransform>` and also writes it, and a system ignores only its own
  writes (`docs/reference/contract/changes.md`). Registered twice, each registration would see the marks of the other, so
  every transform of the world would be recomputed twice per step for ever. It must stay registered once.
- **[fact]** Event handlers run in the event rounds right after `Collision` (`docs/reference/plugins/physics2d.md`).
- **[fact]** Conflicting systems of one phase need a `before`/`after` constraint.
- **[fact]** Detection costs about 46 ms for 100 000 colliders with 228 035 contacts, on one or eight threads
  (`docs/reference/benchmarks/physics2d/README.md`).
- **[fact]** `Collider`, `ColliderSettings` and `Contacts` are in `## Unreleased`, so changing them breaks no release.
- Code style and docs style: `docs/reference/contributor/`.

## 4. Approaches

| | Approach | Gains | Pays |
|---|---|---|---|
| A | Correct in `Collision`, right after detection, then propagate again | handlers, `UpdateAfter` and the render see separated bodies; reuses the pairs already found | a second propagation of the corrected bodies; a dense crowd takes several steps to spread |
| B | Correct at the start of the next `Physics`, from the last step's contacts | no second propagation | on impact a body shows inside the wall for one step |
| C | Sweep each body's movement and stop it before it hits | fast bodies do not cross walls | needs shape casts, which do not exist; between two moving bodies the result depends on the order |

**Chosen: A [user decision].** It is the only one that shows the right frame on impact without shape casts. C would be
reconsidered as an addition for fast bodies when a game needs it.

## 5. Design

The behaviour of §5.1 was shown to the user with the approaches and not corrected; its details are
**[author decision]**, as is everything below not marked otherwise.

### 5.1 What is solid

| Collider | Moved by the response | Blocks others |
|---|---|---|
| with `Body`, no `Parent` | yes | yes |
| without `Body` | never | yes |
| with a `Parent`, with or without `Body` | never | yes |
| with `Sensor` | never | never |

- Solid is the default. `Sensor` is a tag in `physics2d.oly`. A pair where either side is a `Sensor` appears in `Contacts`
  and in the events and is not corrected. `ColliderIndex` still sees sensors; a game filters them by layer.
- A pair where neither side can move is not corrected.
- A pair of the same hierarchy (both reach the same root through `Parent`) is reported and not corrected. Otherwise a player
  with a solid child collider would be pushed by its own child every step, and drift. Only a pair with a `Parent` on some
  side pays the walk to the root **[author decision, after the builder check]**.
- A collider without `Body` may still be moved by the game through `Position` (a moving platform): it pushes bodies and is
  never pushed.
- A `Body` with zero velocity can be pushed. To make an entity immovable, leave `Body` out.
- The pair filter (layer and mask) does not change.

### 5.2 `shapes2d`: `Penetration`

```
struct Penetration { depth: f32, normalX: f32, normalY: f32 }
```

```cpp
std::optional<Penetration> penetration(const WorldCircle& first, const WorldCircle& second);
// and (circle, Obb), (circle, capsule), (Obb, Obb), (Obb, capsule), (capsule, capsule)
```

- The normal has unit length and points from `first` to `second`. Moving `second` by `normal × depth` is the shortest
  translation that leaves the shapes touching.
- It has a value exactly when `overlaps` is true for the pair, up to rounding at zero depth; depth is `>= 0`.
- One shape fully inside the other, and segments of capsules that cross, also give the shortest way out.
- When several directions are equally short (equal centres, for instance), the function picks one fixed, documented
  direction. It never returns a non-finite number for finite shapes.
- Only the six unordered pairs `physics2d` needs. `Aabb` has no overload: a box collider is always an `Obb`.

### 5.3 The response: `physics2d.resolveContacts`

A system in `Collision`, after `physics2d.detectContacts`. No new phase.

Each movable collider has a displacement, zero at the start. The system makes a fixed number of passes (a constant,
initially 4). Each pass handles:

1. the pairs where both sides can move, in the order of `Contacts`;
2. then the pairs where one side can move, deepest first, ties by the order of `Contacts`. The depth for this order is
   measured after item 1 of the same pass, because a crowd may have moved the body since detection.

For each pair it measures `penetration` again, with both shapes translated by their displacement so far. If there is none,
or the depth is not above the slop (§5.4), it skips the pair. Otherwise:

- **Position.** The pair separates by `depth − slop` along the normal. A movable side against an immovable one takes all of
  it; two movable sides take half each.
- **Velocity.** Against an immovable side, the body loses the part of its velocity that goes into that side and keeps the
  rest, so it slides. Between two bodies, if they approach along the normal, both normal velocities become their average
  (equal masses, no bounce). Bodies that already separate keep their velocity.

After the passes, the displacement is added to `Position`. Only entities whose displacement or velocity changed are
written, so change detection stays useful.

Why this order and the re-measure:

- **Walls last** means a crowd cannot leave a body inside a wall it already touched at detection.
- **Deepest first, then measuring again** is what avoids the snag on tile seams. A body sunk slightly into a floor overlaps
  the next tile by a thin sliver whose shortest way out is sideways. The tile under the body is deeper, so it goes first and
  lifts the body; the sliver is then within the slop and is skipped. **[inference]**; a test covers it.

The response only handles the pairs detection found. A body pushed by another body or by a platform into a wall it was not
touching stays inside for that step and is corrected in the next one **[user decision]**; the docs say so. Detecting near
pairs with a margin was rejected: it adds candidates to every step of the most expensive part, and one more setting.

The response is serial and works on a fixed order, so it is the same on any thread count. The order follows the entity
keys, so spawning the same scene in another order may spread a crowd differently; the docs say so.

### 5.4 Slop

`ColliderSettings` gains `penetrationSlop: f32`, default `0.01`, finite and `>= 0` (`OLY_ASSERT` otherwise). It is the depth
the response leaves on purpose, so a resting pair still overlaps in the next step and its contact does not flicker. The docs
say how to pick it: far below what the player can see, and above the rounding of the coordinates the game uses. With `0`,
resting contacts may flicker.

### 5.5 Propagating the corrected bodies

`essentials2d` gains a public function that takes a list of roots and recomputes the `WorldTransform` of each one and of its
descendants, parents first, at once. `physics2d` calls it with the corrected bodies, in `Collision`, after
`resolveContacts`. `essentials2d` keeps the composition and the hierarchy to itself and does not learn about `physics2d`
**[author decision, after the builder check]**.

The cost follows the number of corrected bodies and their descendants, not the size of the world. `propagateTransforms`
sees those bodies as changed in the next step and recomputes them once more; after that, a world at rest recomputes nothing.

Rejected: registering `propagateTransforms` a second time (§3), and `physics2d` writing only the roots, which leaves their
children one step behind.

### 5.6 What each reader sees

- `Contacts` and the events: the pairs found by detection, before the correction. A pair that the correction separates was
  still a contact of this step.
- Handlers of `ContactBegan`, and everything from `UpdateAfter` on: corrected `Position`, `Body` and `WorldTransform`. The
  velocity at impact is gone by then; the docs say so.
- `ColliderIndex`: the poses of detection, so a collider may be off by the correction of that step. Rebuilding the grid
  would pay detection's build twice. The docs say so.

### 5.7 Tests

With the `add-test-case` skill; only the touched plugins' suites run.

`shapes2d`, for each of the six pairs: depth and normal for a known overlap on each side; no value when apart; zero depth
when touching; one inside the other; equal centres; crossing capsules; rotated boxes; agreement with `overlaps` over random
shapes; and, over random shapes, translating by the result leaves the pair touching within a tolerance.

`physics2d`, through the engine:

- body against a static wall for each shape: it ends outside (within the slop) and keeps its tangential velocity;
- two bodies: half each, average normal velocity; separating bodies keep theirs;
- no `Body`, `Parent` and `Sensor`: the table of §5.1;
- a collider without `Body` moved by the game pushes a body;
- an inner corner: the body ends outside both walls;
- a body pressed on a wall by its `Update` velocity for many steps: one `ContactBegan`, no `ContactEnded`;
- a box and a circle sliding over a row of aligned tiles, in both directions, with a constant downward velocity: no loss of
  horizontal velocity;
- a crowd pushing a body that already touches a wall: it stays out of the wall in every step;
- a body pushed into a wall it did not touch: it is out of the wall after the next step;
- a body with an overlapping solid child collider: it does not drift, and the pair is in `Contacts`;
- a child of a corrected body, read in `UpdateAfter`: its `WorldTransform` follows;
- the same scene on 1 and 8 threads: equal `Contacts` and `World` hash;
- a warm step with corrections allocates nothing;
- a death case for an invalid `penetrationSlop`.

`essentials2d`: the new function updates a root, its child and its grandchild, and leaves other entities alone; with
`physics2d` installed and nothing moving, no `WorldTransform` is marked as changed from the second step on.

### 5.8 Benchmark

In `plugins/physics2d/native/bench/`, recorded in `docs/reference/benchmarks/physics2d/`: the step at 1 000, 10 000 and
100 000 colliders with `Body`, against the same scene with every collider a `Sensor`, so the difference is the response; the
propagation of the corrected bodies timed on its own. The scene is reset or kept in motion so that
contacts exist in every measured step. No pass target; the work reports the numbers.

### 5.9 Docs

- `docs/reference/plugins/physics2d.md`: `Sensor`, the response, the slop, §5.6, and the "no response" limit removed.
- `docs/reference/plugins/shapes2d.md`: `Penetration`. `docs/reference/plugins/essentials2d.md`: the new function.
- `docs/reference/limits.md`: the line saying that `physics2d` only integrates velocity is already false **[fact]**; replace
  it with the limits that remain.
- Glossary rows for sensor, penetration, slop and contact response. `CHANGELOG.md`, `## Unreleased`.

### 5.10 Web

`Sensor`, `Penetration` and the new setting reach TypeScript as generated types. The response runs in C++ on `web` too.

## 6. Left to the builder

- Whether the propagation of the corrected bodies is a system of its own or a call inside `resolveContacts`.
- The geometry method of each `penetration` overload.
- How the pairs carry their collider indices from detection to the response, and the layout of the displacement and velocity
  buffers.
- The spelling of the `essentials2d` function and of other names, checked against the glossary.
- The number of passes, if a test shows 4 is wrong.
