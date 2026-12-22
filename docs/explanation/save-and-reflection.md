# Save and reflection

[Docs](../README.md#explanation)

`Engine::save` turns a running game into bytes, and `Engine::restore` turns them back into a game that continues exactly where the first one stopped. Both work from the **reflection table**, the description of every type that `oly-schema` generates from the schema. This page explains why a save holds what the schema reflects, when a C++ resource may join it, why it is an exact copy of the `World`'s storage, and how a save survives a build with other plugins.

What a save holds and when save and restore may be called are in [Save and restore](../reference/contract/save-and-restore.md).

## What the schema declares

The engine can save a type only if it can describe it: its name, size and fields, so another build can recognise it and copy it. The reflection table is that description, and it covers exactly what a `.oly` declares. Registering plain C++ types by macro was considered and rejected: a type would have two descriptions that can drift apart, and the TypeScript client would see only the half that comes from the schema.

The consequence shapes how a game keeps its state. The **true state**, what must survive a save, lives in the schema: components, tags and `.oly` resources. Behaviour lives in free functions over it. C++ resources hold what can be rebuilt (a spatial index, a cache, a handle to the renderer). The inspector depends on the same table, which is why it can list and edit any field of any reflected type with no code per component.

One kind of state fits neither side: a resource that cannot be rebuilt and that a `.oly` cannot describe, because its length varies. The list of pairs that touched in the last step is one. The saved poses do not give it back, since later systems moved the bodies after the detection, and a game that starts from an empty list reports every contact again. For it, a plugin registers the resource with its own write and read functions ([`Engine::saveResource`](../reference/cpp/engine-and-systems.md#enginesaveresource)). This is an exception with a price: the engine sees only bytes. It cannot convert them field by field for another build, show them in the inspector or rewrite an asset handle inside them, so the plugin that writes them also answers for reading old ones. State that a `.oly` can describe stays in the `.oly`.

Components have no such exception. Saving an archetype that holds a component outside the reflection table stops with an assert that names the type. The engine's own tags are in the schema for that reason: the scope tag of each machine is generated with the machine, and `HasChildren` is declared in the transform plugin's `.oly`. If they were not saved, a restore would rebuild archetypes without them, the first frame would move entities between tables to add them back, and the order of rows, which the next steps depend on, would differ from the game that was saved.

The engine's own state follows the same path. The clock and the pause are described in the engine's `app.oly`, so they are saved by the machinery that saves everything else.

## An exact copy of the storage

A save is the `World`'s storage as it is: the entity allocator (generations and the free list, in order), then every live archetype in ascending id, each with its id, its entities and one block of bytes per column, and with the collection count and the empty marks that archetype removal reads. Restoring writes the same archetypes at the same ids and copies each column back as one block when the type matches.

The goal is a continuation that is bit-equal to a game that was never saved. Entity ids, generations and row order all come back exactly, so the restored game spawns the same ids, iterates rows in the same order and draws random numbers in the same sequence. One derived state falls short of it: the [`ColliderIndex`](../reference/plugins/physics2d.md#colliderindex) of `physics2d` is built again from the saved poses, so a query before the first `Collision` after a restore can answer differently. The alternative, creating new entities in any `World` and rewriting every `entity` field through reflection, also serves prefabs and scenes, but changes ids and row order, so the continuation can drift. It is designed for later as a separate operation, not as the save.

Copying storage as it is has two consequences:

- **Restore needs a fresh `World` and `Engine`.** An exact copy cannot be merged into a `World` that has already created archetypes or entities. A game configures a new `World` and `Engine`, restores before the first `frame`, and lets the first `frame` start the game. Loading in the middle of a session means building that new pair.
- **Nothing runs during a restore.** No observer fires and no enter hook runs: the world is restored, not built, and the machines are put back in their saved states. State that observers and hooks would have built is derived state, and the rebuild phase builds it on the first `frame`, for a new game and a restored one alike ([The loop](the-loop.md#phases)).

The format is the engine's own: little-endian, fixed-width, with a table of every saved type's description at its head. Columns are already contiguous arrays, so a column is one copy in each direction. A type with padding is copied field by field into zeroed memory, so a save never holds undefined bytes.

## Asset handles: an index, not a slot

A handle is a slot and a generation in the asset server of one process: copied as bytes, it would name nothing, or another asset, after a restart. So the save is not a pure copy where a handle sits. It holds a table of the live assets, each with its asset type, its path and its owner lease count, and a handle field is written as an index into that table. A restore loads the paths again, waits for those loads as deterministic mode does, so the report can name a path that failed, and then rewrites every handle field to the new slot. The cost is one field-by-field pass over the columns that hold a handle; the columns without one are still copied as blocks.

Only owner leases are saved. The leases a parent holds on its dependencies are taken again when the parent's loader names them, so a dependency comes back shared, with the same counts, without the save describing the graph. A lease is a count with no holder: one held by state the save leaves out, a handle in a C++ resource, comes back as a count that no saved data will release. That keeps the save free of anything but the schema's state, at the price of a rule for the game: keep the handles it releases in saved data, or rebuild them after the restore ([Save and restore](../how-to/save-and-restore.md#6-keep-asset-handles-in-saved-data)).

A file missing on the new machine does not refuse the save, since the rest of the game is still valid: the asset reads `Failed`, and the `LoadReport` lists the path.

## A save from another build

A game ships updates. A player's save was written by a build with other plugins, other fields, maybe a removed mod. Refusing every such save would make every update break saves, so the load is tolerant, by name:

- a type the loading build does not know is dropped, and its entities keep their other components;
- a known type whose layout changed is copied field by field, by field name; a new field starts at zero, and a new `entity` field at the null entity;
- a machine the save lacks starts in its first state, as in a new game.

Some changes have no safe answer: a field whose type changed (an asset type included), an enum value that no longer exists, a saved state the machine no longer has. Those refuse the load. Every check runs before the first write and before the first asset load, so a refused save leaves the `World` and the `Engine` as they were.

Everything that was dropped, zeroed or started, and every asset that did not load again, is listed in the `LoadReport` that `restore` returns, which is the only trace of it. The game decides whether to tell the player.

## What a save does not hold

Scheduled tasks are not saved, and `save` stops while one is pending; a timer that must survive a save is a component or a `.oly` resource ([Game clock](game-clock.md)). Input is not saved: a restore releases every action. Systems, handlers, observers and the C++ resources that no plugin gave to `saveResource` are configuration, which the new `Engine` sets up again before the restore.

## See also

- [Save and restore](../reference/contract/save-and-restore.md), [Save and restore](../how-to/save-and-restore.md)
- [Schema](schema.md): stable ids and namespaces
- [Main architectural decisions](architecture/decisions.md)
