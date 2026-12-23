# Exclusive states and `Vector3`: design

Date: 2026-12-23. Written on `develop` at `713c7b3`. It is stage 8 of `2026-12-22-game-mechanics-roadmap-design.md`, both
pieces in one spec because both are small.

Marking: **[user decision]** was approved in the conversation; **[author decision]** was my choice while writing, which the
user may review; **[fact]** was read in the code.

## 1. Intent

A game writes `.after` only where the order matters. Today two systems that write the same component need an order even
when no step can run both: metamorphosis chains nine systems, one per state, with eight `.after` that mean nothing
**[fact]**. And a game with 3D data stops writing its own vector, as metamorphosis and mare-negra do **[fact]**.

## 2. Goals, non-goals, anti-goals

Goals:

- Two systems whose states never coincide need no order.
- `math` has a `Vector3` with the rules of `Vector2`.

Non-goals:

- Exempting by `whilePaused`, or by states of two different machines, even when one machine is bound under a state of the
  other.
- Rotations, matrices, quaternions and TypeScript functions for `Vector3`. A `Vector3` in place of the fields of
  `essentials3d`.

Anti-goals: a data race after a restriction changes; an order the engine picks without telling the game; a cost per frame
in a game that changes no restriction.

## 3. Approaches

What differs is a restriction that changes after the first frame, when the schedule is already built.

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| 1 | check again at the start of the next `frame` | the error does not point at the call that caused it, so its text names the pair | **chosen [user decision]** |
| 2 | check inside each call | exchanging the states of two systems takes two calls, and the first one reports a false conflict | rejected |
| 3 | forbid the change after the first frame | simplest, but breaks public API that allows it today | rejected |
| 4 | run the pair in sequence when it starts to conflict | nothing stops, but hides an order the game did not choose | rejected |

## 4. Design

### 4.1 The exemption

Two systems of one phase are exempt from the conflict check when there is a machine to which both are restricted and
their masks for it share no state. A system may be restricted to several machines; one such machine is enough.

- It is safe because the states change only in `applyStateTransition`, after every phase of the step, and in
  `startRootMachines`, between the rebuild and the first step **[fact]**. So all systems of one phase run see the same
  states.
- It covers every kind of conflict: component, resource and a system that takes `ecs::World&`.
- A system with no restriction, or with its mask removed, runs in every state and exempts nothing.
- An order the game declares between two exempt systems still holds.
- It applies in every schedule, and on `native` and `web`.

It reverses, for states only, the **[author decision]** of `2026-11-26-phase1-declared-access-design.md` that a
restriction exempts no pair. The part on paused steps stays.

### 4.2 A restriction that changes later

- When registration closes, the engine keeps the pairs that only the exemption let through. No other pair can start to
  conflict because of a restriction: it has an order, or its accesses do not conflict.
- `setSystemStates` and `setSystemStateMask` mark that a restriction changed. The next `frame` checks the kept pairs before
  any system runs. With no change, a frame costs one test of a flag.
- A pair that now shares a state fails as a registration problem does: `OLY_ASSERT` with the conflict text and, with
  asserts off, `std::runtime_error` with the same text. The text also says that a state restriction changed.
- The check repeats on every `frame` until it passes, so a game that catches the exception and corrects the restriction
  goes on **[author decision]**.
- The two calls keep their signatures, and so does `olyEngineSetSystemStates`.

### 4.3 The error of today

The message of two conflicting systems with no order does not change **[author decision]**. The page of the error adds a
third way out, next to an order and to a change of access: restrict both to states of one machine that do not overlap.

### 4.4 `Vector3`

In `math.oly`: `struct Vector3 { x: f32, y: f32, z: f32 }`, so it can be a field of a component and is in the save.

| Function | Rule |
|---|---|
| `+`, `-`, `* float`, `dot`, `cross` | in `float`; `cross` is right-handed |
| `length` | adds the squares in `double`, as `Vector2` does |
| `normalize` | a vector of length 0 is a contract error: `normalize: math::Vector3 has length 0` |
| `mix(from, to, amount)` | per component, with the `mix` of `float` |

All of them give the same bits on `native` and `web`. `vectorOf` keeps refusing a type with a `z`.

## 5. Tests and proof

- The check: disjoint states pass; one shared state, two machines, no restriction on one side and `whilePaused` still
  fail; an exclusive system passes with disjoint states; one disjoint machine among several is enough.
- The change: an overlap fails on the next `frame` with asserts on and off; exchanging the states of two systems between
  two frames passes; correcting the restriction recovers.
- Two exempt systems that write one component run on several threads under `./spur tsan-test`, across a transition.
- `Vector3`: each function, very small and very large lengths, the contract error and a save round trip.
- **The port that closes the stage [user decision]:** metamorphosis, outside this repository, loses its eight `.after` and
  the `Vector3` and operators it wrote. Its rotations stay in the game.

## 6. Documentation

In the same change: `docs/reference/contract/parallel.md` (the rule), `docs/reference/contract/states.md`,
`docs/reference/cpp/engine-and-systems.md` (both calls), `docs/reference/errors.md`,
`docs/how-to/run-systems-in-parallel.md`, `docs/reference/plugins/math.md` and `## Unreleased` of `CHANGELOG.md`. Nothing
goes under `### Breaking`: a game that runs today keeps its order.

## 7. Left to the builder

How the kept pairs are stored, the split of the files, where in `frame` the check sits as long as no system runs before
it, and the exact words added to the error text.
