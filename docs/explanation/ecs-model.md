# The ECS model

[Docs](../README.md#explanation)

Oly stores a game's entities in an archetype ECS. An entity is only a handle; what it is comes from the components it has. Every entity with the same set of components lives in the same table, one column per component. This page explains why the engine chose that layout, why a query is cheap, and what a structural change costs.

The rules a game relies on (which changes are direct, when deferred changes apply, what stays valid) are in [Changes and validity](../reference/contract/changes.md).

## Archetypes

An **archetype** is one combination of components, and it owns a table. The table keeps one column per component with data, all with the same row count, so row `r` of every column belongs to the same entity. Tags take part in the combination but have no column.

The point of the layout is the inner loop of a system. A system that moves things reads `Position` and `Velocity` of thousands of entities. In an archetype table, those values sit next to each other in memory, column after column, with nothing else between them. The loop walks memory in order, the hardware prefetcher keeps up, and the compiler can vectorize the body. The ECS spec sets this as a requirement: iterating one million entities through a query costs at most 1.10 times a hand-written structure of arrays, and across 64 archetypes at most 1.25 times. Both are met ([Benchmark results](../reference/benchmarks/README.md)).

The price is paid elsewhere: an entity whose set of components changes has to move to another table.

## Why a query is cheap

A query names the components it reads and writes, and filters such as `With<Enemy>` and `Without<Parent>`. The `World` caches each query by that description. When the query is first built, it scans only the archetypes that hold its rarest component, through an index from component to archetype. After that, a new archetype is offered to every existing query once, when it is created. So a query never searches: it keeps the list of tables it matches, and iterating it walks that list.

An archetype whose table stays empty for K fixed steps is removed (K is `EngineConfig::archetypeIdleCollections`, 60 by default, 0 never removes). The removal clears the archetype from every cached query and edge, and its id is reused by the next archetype created. So memory stays bounded for a game that keeps creating new combinations, and the cost is that an `Archetype*` or a `RowBlock` is valid only until the next collection. A query still visits its tables in ascending archetype id.

A system takes its queries as parameters, and the engine resolves each parameter once, when registration closes. A system therefore pays no lookup per step to find its query; it starts iterating the cached list.

`eachBlock` exposes the layout directly: one call per table, with a span per column. That is the form the compiler vectorizes best, and the form a TypeScript system uses to cross into WASM once per table instead of once per entity ([Web boundary](web-boundary.md)).

## Structural changes and their cost

A **structural change** is a `spawn`, a `destroy`, or an `add` or `remove` that changes the entity's set of components. Writing a field is not one: it changes bytes in place.

Moving an entity means copying each of its components into the destination table and closing the hole it left. The hole is closed by moving the last row of the table into it (a swap-remove), so one structural change can move a second entity too. That is why a reference or span from `get` or a query is only valid until the next structural change, of any entity, and why the `Entity` handle is the only thing that stays stable. A handle is an index plus a generation; when an entity dies and its index is reused, the generation changes, so an old handle answers "not alive" instead of pointing at the new entity.

The engine keeps the move itself cheap. Each archetype remembers, for each component added or removed, the archetype it leads to and how the columns map between the two. A second `add` of the same component to an entity of the same archetype follows that edge: no hash lookup and no allocation, only the copies. The first move to a new combination pays a hash of the signature and the creation of the archetype, once.

Inside a system, structural changes are deferred to the end of the phase ([The loop](the-loop.md#why-changes-are-deferred)). The command buffer that holds them merges the commands of each entity before applying them, so an entity that gains three components in one phase makes one move, not three.

## Knowing what changed

Many systems only need the entities that changed: a spatial index updates the bodies that moved, propagation recomputes the transforms whose inputs changed. Scanning every row to compare values would cost as much as the work it saves, so the `World` keeps a **change tick** per row and per data component, and a `Changed<T>` filter compares it with the tick of a system's last run ([Change ticks](../reference/contract/changes.md#change-ticks)).

The engine cannot see a write through a reference, so it marks on access instead: a mutable query, a mutable `get` and a mutable `Lookup` mark what they hand out, and the `const` forms do not. The rule is coarse on purpose. A system that takes `T` and writes nothing still reports a change, an extra row for a reader, never a missed one; a system that only reads says so with `const T` and marks nothing.

Each column also keeps its largest tick, so a table where nothing changed is skipped in one comparison, without touching its rows. The ticks are 64 bits wide and never wrap, which removes the comparison tricks and the periodic clean-up pass a narrower counter would need. The cost is 8 bytes per row per data component, and one write beside each mutable access.

## Observers and implied components

Some engine features react to structural changes: an **observer** runs code when an entity gains or loses a component, and an **implied component** is added together with the component that implies it. `essentials2d` uses both: `Position` implies `WorldTransform`, and observers keep the parent index in step.

Both are kept off the hot path. Whether a transition has observers or implications to run is computed when the edge is built and stored with it, and recomputed only when an observer is registered or removed. A transition with no observer therefore costs the same as before observers existed.

Observers do not see a field write. Making every write observable would put a check in every loop that writes a component, which is the cost the layout exists to avoid. A system that must react to written values reads the change ticks instead, at its own run, in bulk.

## See also

- [Changes and validity](../reference/contract/changes.md), [World and entities in C++](../reference/cpp/world-and-entities.md), [Queries in C++](../reference/cpp/queries.md)
- [Cost model](cost-model.md): what these costs mean for a game
- [`ecs`: the archetype ECS](architecture/ecs.md): the layers and indices behind this page
