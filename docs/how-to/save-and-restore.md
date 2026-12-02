# Save and restore

[Docs](../README.md#how-to-guides) · Reference: [Errors](../reference/errors.md), [Known limitations](../reference/limits.md)

Use this to write everything the schema reflects to bytes and load it into a new game, in C++. It assumes a game that builds with `oly_add_game`, so `setUpGame` declares the schema.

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

A save that this build cannot read is a refusal in the report, not a crash, and nothing changes: the magic is wrong, the format version is not the one this build reads, the data ends early, or the save contradicts itself. Show the player the `refusal` text and start a new game.

A save from a build with a different schema needs the tolerant load, which the first version of `restore` does not do yet: it refuses with "the save comes from another build".
