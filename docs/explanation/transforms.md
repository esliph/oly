# Transforms

[Docs](../README.md#explanation)

Every game gets five components from the plugin of its dimension: `Position`, `Rotation` and `Scale`, which the game writes; `Parent`, which nests one entity under another; and `WorldTransform`, which the engine computes. This page explains why the place of an entity in the world is derived and never written, how the engine keeps it current, and what the hierarchy costs.

The components, their fields and the systems that maintain them are in [essentials2d](../reference/plugins/essentials2d.md) and [essentials3d](../reference/plugins/essentials3d.md).

## Local and derived

`Position`, `Rotation` and `Scale` are **local**: relative to the parent, or to the world when there is none. A turret on a ship stores where it sits on the ship, and moving the ship moves the turret without touching it. `WorldTransform` is **derived**: the composition of the entity's locals with its parent's `WorldTransform`, up the chain.

Keeping one written value and one derived value is what makes nesting cheap to use. If games wrote world positions, moving a parent would mean finding and moving every descendant by hand. If games wrote both, the two could disagree. With locals as the only truth, the engine owns one rule for the composition, and every reader (drawing, collision, a camera) reads the same `WorldTransform`.

The rule is a plain translate, rotate and scale, with no shear. A missing `Rotation` counts as none and a missing `Scale` as 1, so an entity with only a `Position` costs one component.

## How `WorldTransform` stays current

`Position` implies `WorldTransform`: adding one adds the other in the same change, so an entity that has a position always has a world transform ([The ECS model](ecs-model.md#observers-and-implied-components)). When the `WorldTransform` arrives, an observer computes it at once from the locals and the parent. A bullet spawned by a system in `Update` already has the right world transform when a collision system in `UpdateAfter` reads it.

After that, a system recomputes it once per fixed step, in the `Propagation` phase, and only where something changed since its last run: a root whose `Position`, `Rotation`, `Scale` or `WorldTransform` changed, and a child whose own components changed or whose parent's `WorldTransform` changed. The result is the same as a full recompute; an entity that stood still costs nothing ([Change ticks](../reference/contract/changes.md#change-ticks)). The phase runs after `Update` and before `UpdateAfter`, and `physics2d`'s `Physics` phase runs before it, so collision and drawing see the movement of the current step. A local changed in `UpdateAfter` reaches `WorldTransform` in the next step. A system that moves roots after `Propagation` calls `propagateFrom` to get the new `WorldTransform` at once; those entities are recomputed once more in the next step. This placement is the reason the plugin declares a phase of its own instead of asking for the end of `Update` ([Plugins](plugins.md#order-never-depends-on-install-order)).

## The hierarchy

The plugin keeps an index from each parent to its children, so destroying a parent can destroy its descendants and propagation can visit children after their parents. Observers on `Parent` keep the index in step with the `World`. A parent also carries the tag `HasChildren`, added with its first child and removed with its last.

The tag is declared in the plugin's `.oly`, so a save holds it. A save holds the `Parent` components but not the index: the index is derived state, and the plugin rebuilds it in the rebuild phase on the first frame, for a new game and a restored one alike ([Save and reflection](save-and-reflection.md)).

Two consequences follow from building on observers. A `Parent` changed by writing its field through `get` skips the observer, so the index no longer matches; re-parenting is an `add` of a new `Parent`. And the implication of `WorldTransform` by `Position` is registered on the `World`, which outlives the `Engine` and cannot forget an implication, so the plugin installs once per `World`.

## What it costs

Propagation costs a pass over the roots that changed and a walk over the children. A table of roots where nothing changed is skipped without visiting its rows; in a table with a change, only the changed rows are recomputed, in passes for `Position`, `Rotation` and `Scale`. Children are walked in a cached parent-before-child order, rebuilt when a `Parent` is added or removed; each child pays a check of its own ticks and its parent's, and only a changed child pays the lookups by entity for its locals and its parent.

So the cost follows what moves, not what exists: a level full of static scenery costs little each step. The numbers below were measured before propagation became incremental, so they are the cost of a step where every entity moved. Measured with `essentials2d_bench_propagation` on 2026-11-17 (release, Docker, 8 CPUs at 3.1 GHz, medians of 10 repetitions), a root cost 1.4 ns per entity at 1 000 entities and 3.1 ns at 100 000, and a child, with 8 children per parent, 26.6 ns and 36.2 ns. Nesting is worth it where the relationship is real (turrets, attached effects), not as a way to group entities that move on their own.

Parents and non-parents live in different archetypes because of the `HasChildren` tag, so a game with a deep hierarchy has more tables than one with none.

## See also

- [Attach one entity to another](../how-to/gameplay/attach-one-entity-to-another.md)
- [Plugins](architecture/plugins.md#essentials): how the plugin is built
