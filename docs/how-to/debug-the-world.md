# Debug the world

[Docs](../README.md#how-to-guides)

Find out why the `World` is not what you expect: a broken invariant, an unexpected shape, or a value you want to see or change while the game runs. It assumes a game built with `oly_add_game`, and a test or a tool that reaches its `World` and `Engine` ([Test a desktop game](test-a-desktop-game.md)).

## 1. Check the invariants after each step

`checkInvariants` finds a corrupted `World` at the step that corrupted it. Call it after each `frame` of a test:

```cpp
#include "oly/ecs/diagnostics.hpp"

const auto invariants = oly::ecs::checkInvariants(world);

if (!invariants) {
  std::fprintf(stderr, "%s\n", invariants.error().c_str());
  return 1;
}
```

The error names the broken invariant and the object, for example `I-3 e=4:1`. The invariants are listed in the [ECS specification](../superpowers/specs/2026-10-16-ecs-archetype-spec.md).

## 2. Read the shape of the world

When the invariants hold but the world is not what you expect, read its statistics:

```cpp
const oly::ecs::WorldStats statistics = oly::ecs::stats(world);
```

`statistics.liveEntities` counts the live entities, and `statistics.archetypes` lists each archetype with its component ids, its entity count and its memory. Many archetypes with few entities each point to tags that come and go ([Cost model](../explanation/cost-model.md)).

## 3. Inspect and edit the world while the game runs

On the desktop, turn on the inspector panel: add `inspector_imgui` to `PLUGINS` in `cmake/game.cmake` ([inspector-imgui](../reference/plugins/inspector-imgui.md)).

```cmake
oly_add_game(<target>
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${gameSources}
  DEPENDS ecs app input native_host
  PLUGINS inspector_imgui)
```

To keep the panel out of the build you give to players, list it in `DEV_PLUGINS` instead of `PLUGINS`, and wrap the code that uses it in `#if OLY_DEV_PLUGINS` ([CMake](../reference/cmake.md#oly_add_game)).

Run the game with `./oly run`. The panel lists the resources, the archetypes and the entities of each, shows the fields of the selected entity, and edits a field you change. Its `Pause` box pauses the game.

From code, the `inspector` plugin, which `inspector_imgui` turns on, reads and writes a field by path ([inspector](../reference/plugins/inspector.md)):

```cpp
oly::inspector::Plugin& inspector = engine.plugin<oly::inspector::Plugin>();
const oly::inspector::WriteError error = inspector.write(player, "game::Health.value", "10");
```

A refused write returns an error other than `WriteError::None` and changes nothing. Both plugins are native only.

## In TypeScript

The check is a method of the world, and it returns `null` when the world is consistent:

```ts
const problem = engine.world.checkInvariants();

if (problem !== null) {
  throw new Error(problem);
}
```

## See also

- [Changes and validity](../reference/contract/changes.md): when a handle is alive and when a change applies.
- [World and entities in C++](../reference/cpp/world-and-entities.md): `checkInvariants` and `stats`.
- [inspector](../reference/plugins/inspector.md) and [inspector-imgui](../reference/plugins/inspector-imgui.md).
- [ECS model](../explanation/ecs-model.md).
