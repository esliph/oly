# inspector_imgui

[Reference](../../README.md#reference) · [Plugins](README.md)

The inspector panel: a Dear ImGui window over the game, on the desktop host, that lists the `World` and edits its fields through [inspector](inspector.md).

## Turn it on

`PLUGINS inspector_imgui` in `oly_add_game` of a `native` game ([CMake](../cmake.md)). It depends on `inspector`: turning it on also turns `inspector` on, installed before it.

```cmake
oly_add_game(<target>
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${gameSources}
  DEPENDS ecs app input native_host
  PLUGINS inspector_imgui)
```

| | |
|---|---|
| CMake target | `oly::inspector_imgui` |
| C++ namespace and header | `oly::inspector_imgui`, `oly/inspector_imgui/plugin.hpp` |
| environments | `native`, in a build with `OLY_BUILD_NATIVE_HOST`; elsewhere `PLUGINS inspector_imgui` stops configure with `unknown plugin inspector_imgui` |

The plugin has no schema. It declares [`sdl_renderer`](sdl-renderer.md) (`PLUGINS inspector sdl_renderer`) and draws only on `sdl_renderer::Device`: a game that chooses another `GpuDevice` and installs the inspector stops at registration with the "frame resource ... not inserted" error. It needs the [`Window`](../native-host.md#the-window) that `runGame` installs as a frame resource before `setUpGame`. Without a `Window` (a headless run, or a test with no window), installing it registers no phase and no system, and creates no ImGui context.

The device exists only when registration closes, so the plugin builds its panel (the ImGui context, its backends and the event filter) on the first run of `inspector_imgui.buildPanel`, in the first frame. The first frame shows no panel yet.

## Phases

### `oly::inspector_imgui::Panel`

An extraction phase, after `oly::app::Extract`. It holds the system that builds the panel: that system takes the whole `World`, so it runs alone, after every system of `Extract`, and a game needs no order against it.

### `oly::inspector_imgui::Overlay`

A render phase, after `oly::app::Render`. It holds the system that draws what the panel built.

## Systems

| Name | Runs in | What it does |
|---|---|---|
| `inspector_imgui.buildPanel` | `Panel` | runs the frame of ImGui, reads the `World` and applies the edits; exclusive, so `Panel` runs after `Extract` |
| `inspector_imgui.drawOverlay` | `Overlay` | draws the panel with the renderer of `sdl_renderer::Device`, between `beginFrame` and `present` |

The plugin also registers an event filter on the `Window` ([Native host](../native-host.md#event-filters)).

## The panel

One window, "Inspector", at the top left of the game window, 420 by 300 window pixels, which the player can move, resize and collapse. From top to bottom:

| Part | What it does |
|---|---|
| `Pause`, `Refresh` | `Pause` calls `Engine::pause` or `Engine::resume`; `Refresh` rebuilds the listing at once |
| Resources | the inserted `.oly` resources, as a tree of fields |
| Archetypes | every archetype with its types and its row count; selecting one lists its entities |
| the entity list | 50 entities of the selected archetype, with `<` and `>` to page, and a field `entity` that takes any `<index>:<generation>` on Enter |
| the selected entity | its components and tags, as a tree of fields; `not alive` next to an entity that is dead |

A field is drawn by its type:

| Field | Widget |
|---|---|
| a number | a text box; Enter commits the text through `write` |
| an enum | a list of the value names |
| an `entity` | read-only text |
| a `handle` | read-only text: its path and state, `null` or `stale` |

A refused write shows its reason next to the field:

| `WriteError` | Text |
|---|---|
| `UnknownPath` | `unknown path` |
| `DeadEntity` | `the entity is dead` |
| `DoesNotFit` | `does not fit the field` |
| `UnknownEnumValue` | `not a value of the enum` |
| `EntityFieldIsReadOnly` | `an entity field is read-only` |

The listing, the entity page and the rows are rebuilt every 0.5 s of game time while the panel is open, after a write, and on `Refresh`. While the game is paused the game time stops, so only a write or `Refresh` rebuilds them.

## Input and rendering

- A mouse press or motion over the panel, while a list of the panel is open, or during a drag that started on it does not reach the action map. A key press does not reach it while a field of the panel has the keyboard.
- Every release reaches the action map, so an action cannot stay held.
- The panel draws in window pixels: it turns off the renderer's logical presentation while it draws, and restores it after.
- It writes no `imgui.ini`, and leaves the cursor, `SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH` and `SDL_HINT_MOUSE_AUTO_CAPTURE` as the game set them.
- A second `Engine` on the same `World` takes the panel over.
