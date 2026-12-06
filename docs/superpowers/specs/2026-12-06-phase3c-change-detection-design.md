# Oly — phase 3c: change detection — design

Date: 2026-12-06. Written on `feature/engine-AAA` at `38d447b`, after plan 3b closed. A short design that settles what
`2026-12-03-phase3-jobs-determinism-design.md` (called *the phase 3 spec* below) left open for plan 3c; it does not
replace it, and its §5.6 stays the design of change detection. Its gate is row 11 of the roadmap's acceptance matrix,
and plan 3c closes phase 3.

Marking as in the phase 3 spec: **[user decision]**, **[author decision]**, **[fact]**, **[inference]**,
**[hypothesis]**.

## 1. Intent

A system asks for the rows whose component changed since it last ran, and tables with no change are skipped without
visiting their rows (phase 3 spec §2, row 11). `propagateTransforms` in `essentials2d` and `essentials3d` becomes the
consumer that proves it. This design decides the width of the tick and how the incremental propagation finds the
children it must recompute.

## 2. Constraints found

- **[fact]** `propagateTransforms` recomputes every root through three queries (`Position`, `Rotation`, `Scale`, each
  with a mutable `WorldTransform` and `Without<Parent>`), then walks the whole breadth-first `hierarchy.order` every
  step (`plugins/essentials2d/native/src/propagation.cpp`; `essentials3d` has the same shape).
- **[fact]** `app::Lookup<T>` holds only the `World` (`engine/runtime/app/include/oly/app/system_parameters.hpp:133-156`),
  so today it cannot know when its system last ran.
- **[fact]** Row 2 passed at a p50 ratio of 0.287 against the 0.35 gate (`docs/reference/benchmarks/enxame/README.md:156`),
  measured before any marking existed. `moveHorde` writes `Position` on all 100 000 rows of S1 every step
  (`games/enxame/native/horde.cpp`).
- **[inference]** The tick counter advances once per system run, about 30 systems at 60 Hz, near 1 800 per second: a
  32-bit counter wraps in about 27 days of running, so the phase 3 spec's requirement on long runs is real.

## 3. Approaches

**Width of the tick.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| a | 64 bits, row ticks and column ticks | never wraps in practice: no wraparound code, no periodic pass; 8 B per row per column, as many bytes as `Position` | **chosen [user decision]** |
| b | 32 bits, compared by wrapping subtraction, with a periodic pass that clamps old ticks (Bevy) | half the memory; edge code, and a pass over every tick column that makes a step spike, which the p99 reads | rejected |
| c | Measure both on S1 and S2 first | settles the bandwidth question by measurement; delays the design for a cost that is not on the gate | rejected |

**How the incremental propagation knows a parent was recomputed.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| a | `Lookup<T>` gains `changed(entity)`: the row's tick against the system's last run. A child asks whether its parent's `WorldTransform` changed | no new structure, one 8 B read per child; reusable by any system with a `Lookup` (the inspector, phase 6's extraction); also catches a `WorldTransform` written by someone else; public API | **chosen [user decision]** |
| b | A set of entities recomputed in this run, in the `Hierarchy` resource | no `ecs` API change; a hash insert and lookup per child; one more structure to keep coherent through `restore`; misses a foreign write | rejected |
| c | A flag per position of `hierarchy.order`, with a parallel vector of the parent's index | sequential and cheap; the parent index must follow `rebuildOrder` and the observers, the most fragile of the three | rejected |

## 4. The design

1. **Ticks are `uint64_t`** **[user decision]**, in every table column (one per row) and in each column's largest tick.
   The `World`'s counter and each system's last-run tick are `uint64_t` too. Nothing wraps; no clamp pass exists.
2. **`Lookup<T>::changed(entity)`** **[user decision]** answers whether the row of `T` for `entity` has a tick newer than
   the last run of the system that holds the `Lookup`. It exists for `Lookup<T>` and `Lookup<const T>`, not for a tag
   (a tag has no column). The `Lookup` gets the last-run tick from the run context, as `Query` already gets it
   **[author decision]**. A dead entity or one without `T` is a contract error, like `get` **[author decision]**:
   `changed` asks about a row the caller knows exists.
3. **The incremental propagation** **[author decision]**:
   - A root is recomputed when `Position`, `Rotation` or `Scale` changed: the three queries gain `Changed<T>` on their
     local component, so they visit, and mark, only the changed rows.
   - A child, walked in `hierarchy.order`, is recomputed when its own `Position`, `Rotation`, `Scale` or `Parent`
     changed, or when `worlds.changed(parent)` is true. A parent recomputed earlier in this run has this run's tick, and
     breadth-first order puts it before its children, so the answer is already right when the child is reached.
   - A row that moved tables (an `add` or a `remove` of another component) is marked in every column it keeps (phase 3
     spec §5.6), so removing `Rotation` from a child recomputes it with no special case.
   - The result equals a full recompute bit for bit (phase 3 spec §6).
4. **Marking on a mutable iteration** **[author decision]**: an unfiltered mutable `each`, `eachBlock` or parallel block
   writes the tick of its whole row range once, before the callback, as one fill per column rather than one store per
   callback call; a query with `Changed<T>` marks only the rows it visits. The fill keeps the tick write out of the
   user's loop, so it cannot stop the compiler from vectorizing the callback.
5. **Row 2 holds after 3c** **[author decision]**: S1 at 100 000 on 8 threads is measured again against phase 0 at the
   end of plan 3c and must still be at most 0.35 at the p50. The marking adds a store per written row on the hot path,
   and the 0.287 of plan 3a was measured without it. **[hypothesis]** `moveHorde`'s neighbor search dominates, so the
   ratio moves little. The other scenarios' ratios are recorded, not gated.
6. **The rest is the phase 3 spec's §5.6, §5.8 and §5.10 as written**: the tick as a counter of system runs, the ticks
   given in dispatch order, "changed since this system last ran", marking on every mutable access in the `ecs` layer,
   the restore and inspector duties, ticks not saved, `Changed<T>` out of the C API and TS (`limits.md`), the new
   invariant on column ticks and the docs.

## 5. Verification

The phase 3 spec's §6 rows for row 11 stand. This design adds:

| Criterion | Proof | Command |
|---|---|---|
| `Lookup::changed` | an `app` test: a write in `Update` is seen by a reader in the next step; no write, no change; a dead entity asserts in `contract_death` | `./spur test` |
| A child follows a recomputed parent | `essentials2d` and `essentials3d` tests: moving only a root recomputes its subtree, three levels deep; removing a child's `Rotation` recomputes it | `./spur test` |
| Ticks are 64 bits | the type in the test of the invariant on column ticks | `./spur test` |
| Row 2 holds | `compare.sh` S1 at 100 000, 10 repetitions, 8 CPUs, the measurement override | `ENXAME_THREADS=8 sh games/enxame/compare/compare.sh 5eec212 <head>` |

## 6. Left to the builder

- The names: of `Changed<T>`, of the tick type, of the `World`'s counter.
- Where the run context hands the last-run tick to `Lookup`, and how exclusive systems, handlers, hooks, tasks and
  observers take the current counter.
- How the C API's mutable column view and `olyComponentGet` reach the marking.
