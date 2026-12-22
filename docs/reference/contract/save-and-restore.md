# Save and restore

[Reference](../../README.md#reference) · Why: [Save and reflection](../../explanation/save-and-reflection.md)

What a save holds, when `save` and `restore` may be called, and what a restore does with a save from this build or from another one. The calls: [Engine and systems in C++](../cpp/engine-and-systems.md#save-and-restore), [Engine and systems in TypeScript](../typescript/engine-and-systems.md). To use them: [Save and restore](../../how-to/save-and-restore.md).

## What a save holds

A save is bytes in a self-describing format, version 4. It holds:

| Part | Content |
|---|---|
| types | the descriptor of every type the save names, from the reflection table, with the structs, enums and asset types its fields name |
| entities | the generation of every entity slot and the free slots in the order the next `spawn` takes them |
| archetypes | every live archetype in ascending id, with its id, its entities in row order and one block of values per data component; the free archetype ids, listed one by one so the file size bounds them, the collection count, and for an empty archetype the collection count when it became empty |
| resources | every resource in the `World` that the schema declares (a `resource` of a `.oly`) |
| C++ resources | every resource registered with [`saveResource`](../cpp/engine-and-systems.md#enginesaveresource), in registration order: its name and the bytes its own `write` made |
| clock | the steps run, the accumulator and the pause request (`app::Clock`) |
| machines | each active machine with its state, by qualified name |
| assets | every live asset of the asset server, in slot order: its asset type, its path and its owner lease count |

- A version 1 save, which has no ids, restores with ids in listed order, no free ids, the collection count at 0 and every empty archetype marked at 0. A restore that drops a component the build no longer has, and so merges archetypes, also uses that rule. A save restored by the build that wrote it continues bit-equal to a game never saved, removals and id reuse included. The one exception is [`ColliderIndex`](../plugins/physics2d.md#colliderindex) of `physics2d`: until the first `Collision` after the restore it holds the saved poses, so a query in that window can answer differently, and the game can diverge from there.
- The components are those of the schema, tags and the scope tags of machines included: an entity keeps its scope.
- Padding bytes are written as zero: the same `World` gives the same bytes.
- A handle field is written as an index into the assets, not as its slot; a null handle, and a stale one, as null. The leases an asset's parents hold are not written: the parents' loads take them again.
- A version 2 save has no assets and no handle field.
- A version 1, 2 or 3 save has no C++ resource.
- The bytes of a C++ resource are opaque to the engine: `write` chooses them, so equal bytes for equal `World`s are its job, and an asset handle in them is not rewritten. An `Entity` in a save the engine wrote keeps its meaning, since every entity comes back with its handle. In a damaged file it may name an entity that is not alive, and `read` gets only the bytes: code that takes an `Entity` from the resource checks `World::isAlive`.

## What a save does not hold

- Scheduled tasks, pending events and pending state requests: `save` refuses to run while one is pending.
- A resource with no qualified name that no one gave to `saveResource`: it is left out with no error. An owner lease it holds is still counted in the assets, so it comes back as a count with no holder.
- The data of the assets: a restore loads their paths again.
- Systems, handlers, state hooks, observers, plugins, implications and bindings: the game registers them again before it restores.
- The input state, the time of the last `frame` call and the interpolation.
- The `ColliderIndex` of `physics2d`. The first `frame` builds it from the saved poses, while the game never saved holds the poses before the last contact response until the next `Collision` ([`ColliderIndex`](../plugins/physics2d.md#colliderindex)): a query in that window can answer differently, and the game can diverge from there.

## When save may be called

`save` is a contract error unless all of these hold:

- it runs outside `frame`, so never from a system, a handler, a task or a hook;
- a reflection table is declared (`setUpGame` declares it);
- no event, no state request and no scheduled task is pending;
- every component in the `World` is a schema type in the reflection table;
- no entity is reserved by a `CommandBuffer` that was not flushed;
- every resource registered with `saveResource` is in the `World`, and its `write` makes at most 4294967295 bytes.

An event emitted by an extraction phase or outside `frame` stays pending until the next step dispatches it ([Events](events.md#when-events-are-dispatched)).

## When restore may be called

`restore` is a contract error unless all of these hold:

- the `Engine` has not run its first `frame` call, and has not restored before;
- a reflection table is declared;
- the `World` never held an entity;
- every resource registered with `saveResource` is in the `World`.

`saveResource` after `restore` is a contract error: the save could not give that resource back.

The game configures the `Engine` first (`setUpGame`, resources, systems, bindings), then restores, then calls `frame`.

## What restore does

- Every entity comes back with its handle, its generation and its row order; the free slots come back in their order, so the next `spawn` gives the handle it would have given.
- A `.oly` resource the save holds replaces the one the game inserted, or is inserted. A resource the save does not hold keeps its value.
- A resource registered with `saveResource` becomes the value its `read` made from the saved bytes. Every `read` runs before the first write. One the save does not hold, as in a version 1, 2 or 3 save, keeps the value the game inserted.
- The clock comes back: `time`, the accumulator and the pause request.
- Each machine the save holds is set to its saved state with no hook.
- A machine the save lacks starts in its first state: a root machine, and a machine bound under a state a root machine starts in, in the first `frame` call with its `onEnter` hooks; a machine bound under a state a restored machine is in, at once, with no hook. The report lists it in `startedMachines`.
- No observer runs. A query taken before the restore sees the restored rows.
- Every held button is released.
- Each saved asset is loaded again from its path, with its owner lease count, and the restore waits for those loads and for the dependencies they name, as deterministic mode does. A dependency comes back shared by its parents, with the counts it had. Every handle field is rewritten to the restored handle, a null one stays null. A path that fails to load still restores: the asset reads `Failed`, and the report lists it in `failedAssets` as `<path>: <error>`. A path this build cannot load at all (no loader for its asset type, or for its extension) is listed there too, by cause, and the handles to it are null.
- The first `frame` call then runs as for a new game ([The loop](loop.md#the-first-frame)): the rebuild phases run, the root machines the save lacks start, and the time is recorded with no step.

## A save from another build

When every type of the save is the same in this build (fields, types, offsets and enum value names), the columns are copied as they are. Otherwise the type is converted field by field, matched by name:

| In the save | In this build | What restore does | In the report |
|---|---|---|---|
| a component, tag or resource | absent | drops it; each entity keeps its other components | `droppedTypes` |
| a C++ resource | not registered with `saveResource` | drops it | `droppedTypes` |
| a machine | absent | drops it | `droppedMachines` |
| a field | absent | drops the field | `droppedFields`, `<type>.<field>` |
| absent | a field | zero, or `NullEntity` for an `entity` field | `zeroedFields`, `<type>.<field>` |
| an enum value | a value of the same name at another position | the value of that name | nothing |
| a state | the same qualified name at another index | the state of that name | nothing |
| absent | a machine | starts it ([What restore does](#what-restore-does)) | `startedMachines` |
| an asset | no loader for its type and extension | the handles to it are null | `failedAssets`, `<path>: <error>` |

- Field order and offsets do not matter.
- Two saved archetypes that differ only by a dropped type become one, rows in saved order.

## A refused save

A save this build cannot read is a refusal: the report holds the reason, and the `World` and the `Engine` are unchanged. `restore` refuses a save when:

- it is not a save, its format version is not 1 to 4, it ends early, or it contradicts itself (a handle that names no asset of the save, or an asset of another type than its field's, an asset or a C++ resource listed twice, an asset path that is absolute or has a `..` component);
- a type is a component in one build and a resource in the other, or any other change of kind;
- a field changed its type, its array length or the struct, enum or asset type it names;
- a saved enum value has no name in this build;
- a saved state no longer exists in its machine;
- a saved machine is bound under a state that its parent machine is not in, in the save;
- a type the save holds cannot be loaded from bytes in this build (not trivially copyable, or another size than its schema type);
- the `read` of a C++ resource returns an error.

The reasons, as text: [Errors](../errors.md).
