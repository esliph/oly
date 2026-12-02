# Save and restore

[Docs](../README.md#how-to-guides) · Reference: [Errors](../reference/errors.md), [Known limitations](../reference/limits.md)

Use this to write everything the schema reflects to bytes and load it into a new game, in C++. From the C API and TypeScript the calls are `olyEngineSave` and `olyEngineRestore`, and `engine.save()` and `engine.restore(bytes)` ([C API](../reference/c-api.md#save-and-restore), [Engine in TypeScript](../reference/typescript/engine-and-systems.md#save-and-restore)). It assumes a game that builds with `oly_add_game`, so `setUpGame` declares the schema.

## 1. Save between frames

```cpp
std::vector<std::byte> bytes = engine.save();
```

`save` writes the entities and their components, the resources your `.oly` declares, the clock (`engine.time()` and the pause) and the machines that are active, each with its state. It does not write anything the schema does not declare: a C++ resource a plugin inserts in `install`, an observer, a system or a scheduled task.

It stops on `OLY_ASSERT` when it is called inside a frame, with an event, a state request or a scheduled task pending, before `declareReflection`, or when the `World` holds a component that is not a schema type. Call it between two `frame` calls, and keep a task that must survive a save in a component or a resource.

## 2. Restore into a fresh engine

Make a new `World` and `Engine`, call `setUpGame`, do the rest of your configuration (resources from a file, systems, bindings), and then restore, before the first `frame`:

```cpp
oly::ecs::World world;
oly::app::Engine engine(world);
oly::app::setUpGame(engine);

const oly::app::LoadReport report = engine.restore(bytes);

if (!report.loaded()) {
  // report.refusal says why; the World and the Engine are as they were
}
```

`restore` runs once, on a `World` that never held an entity. The entities come back with the same handles, the same generations and the same free slots, so the next `spawn` gives what it would have given. The machines come back in their saved states with no `onEnter` hook; the machines the save does not hold start in their first state. The first `frame` only takes its time, as the first frame of a new game does, and runs the rebuild phase (`app::RebuildDerived`) first, so state you derive from the saved state is built by the same systems after a restore and after a new game.

A resource you insert in configuration and the save does not hold keeps its value. A `.oly` resource the save holds replaces the one you inserted.

## 3. A refused save

A save that this build cannot read is a refusal in the report, not a crash, and nothing changes: the magic is wrong, the format version is not the one this build reads, the data ends early, the save contradicts itself, a field changed its type, a saved enum value has no name in this build, a saved state no longer exists, or a saved machine is bound under a state its parent machine is not in (or its parent is not in the save). Show the player the `refusal` text and start a new game.

## 4. A save from another build

When every type in the save is the same in this build (same fields, types, offsets and enum value names), `restore` copies the saved columns as they are. When a type is not, it converts that type by name, and the report says what it did:

| In the save | In this build | What `restore` does | Report |
|---|---|---|---|
| a type (or a machine) this build does not know | none | drops it; an entity keeps its other components | `droppedTypes`, `droppedMachines` |
| a field | none | drops the field | `droppedFields`, as `<type>.<field>` |
| none | a field | zero, or the null entity for an `entity` field | `zeroedFields`, as `<type>.<field>` |
| an enum value | a value of the same name, at another position | the value of that name | none |
| none | a root machine | starts in its first state in the first frame, with its `onEnter` hooks | `startedMachines` |

Two saved archetypes that differ only by a dropped type become one archetype, rows in the saved order. Field order and offsets do not matter: fields are matched by name. A field that changed its type (a `u32` that is now an `f32`, or an array that changed length) cannot be converted, and the save is refused.

A machine bound under a state of a machine the save restores, and absent from the save, starts in its first state with no hook, because the restore already placed its parent.
