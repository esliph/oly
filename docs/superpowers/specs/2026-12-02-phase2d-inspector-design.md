# Oly — phase 2d: the inspector — design

Date: 2026-12-02. Written on `feature/engine-AAA` at `3044f59`. The last plan of phase 2 of
`2026-11-24-aaa-roadmap-design.md` (the roadmap) and an addendum to `2026-11-27-phase2-reflection-plugins-design.md`
(the phase 2 spec, §5.14 and §5.15). It restates no decision of the phase 2 spec; it fixes the ones that spec left open.
2d closes row 7 of the acceptance matrix and phase 2 (`plans/2026-12-01-phase2c-save-restore.md`, "Decisions this plan
adds").

Marking: **[user decision]** was decided in the conversation; **[author decision]** was my choice while writing, which
the user may review; **[fact]** can be checked in the repository; **[hypothesis]** needs a measurement or a build.

## 1. Intent

A person running the Enxame on the desktop can look at the world and change a value, with no code per component. That is
the half of row 7 that 2c left: the inspector edits a field of a nested struct, an array element, an enum and a `u64`
through the reflection table only.

The inspector is a way to look and to adjust, not an editor. It exists to prove that reflection is enough to build a
generic tool (roadmap §2, non-goals).

## 2. Goals, non-goals, anti-goals

Goals:

- `inspector` (`plugins/inspector`): lists archetypes, entities and `.oly` resources, and reads and writes any field by
  path, through the reflection table. It needs no window and is tested without one.
- `inspector_imgui` (`plugins/inspector_imgui`): the Dear ImGui front end over `SDL_Renderer`. It lets the user pick an
  entity, see its components as a tree of fields, edit them and pause the simulation.
- The native host hands a front end the window, the renderer and the SDL events, without naming any plugin.
- The desktop Enxame turns the inspector on, and a click on the inspector does not reach the game's action map.

Non-goals **[author decision]**:

- State machines, events, scheduled tasks and the action map are not shown. No row asks for them (roadmap rule 6).
- Picking an entity by clicking in the world. It needs a camera and a transform, which are game and 2D concepts.
- Editing a field of type `entity`. It is shown and read-only: a wrong id points at another entity, and no row asks for it.
- A visual inspector on `web` (roadmap rule 2); `limits.md` already says so.
- Choosing between two providers of one role: phase 5 (phase 2 spec §5.14).

Anti-goals (a result that does one of these fails even if it works):

- A line of code per component or per game type in either plugin.
- The host, `app` or any module naming a plugin, or depending on Dear ImGui (roadmap rule 1 and `CLAUDE.md`).
- What the front end consumes depending on install order.

## 3. Constraints

- **[fact]** The host's loop is: apply every pending SDL event through `InputTranslation::apply`, clear, `engine.frame`,
  present (`engine/environments/native/host/src/run.cpp`). `apply` converts mouse events to the renderer's logical
  coordinates in place (`input_translation.cpp`), so an event offered before it still holds window coordinates.
- **[fact]** `native_host` is a module (`oly_add_module`), and a plugin lists modules in `DEPENDS`
  (`cmake/OlyPlugin.cmake:201`, `:208`). The native host and SDL build only with `OLY_BUILD_NATIVE_HOST`
  (`cmake/Dependencies.cmake`); SDL is pinned at `release-3.2.30`.
- **[fact]** The Enxame sets `SDL_SetRenderLogicalPresentation(..., LogicalWidth, LogicalHeight, LETTERBOX)` and inserts
  its own `View{renderer}` in `onStart` (`games/enxame/desktop/window_game.cpp`).
- **[fact]** `World::image()` copies the generations vector and lists archetypes in creation order with their rows; it is
  `OLY_ASSERT`-guarded against a pending reserved entity (`world.hpp:120`). Writes go through `World::getById` and
  `tryResourceById`. `oly::ecs::findComponentId(StableId)` is public (`component.hpp:34`), and `Engine::reflection()`
  returns the table the game declared.
- **[fact]** `Engine::pause()` and `resume()` are requests applied at stage 5 (`engine.hpp:335`, `:364`).
- **[fact]** A plugin declares frame phases and exclusive systems under phase 1's rules (declared access, a total order of
  phases).
- A public API change updates `docs/` and `CHANGELOG.md` `## Unreleased` in the same change (`CLAUDE.md`).

## 4. Approaches

**How a front end sees the SDL events and the window.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | The host inserts a `native_host::Surface` resource (window, renderer) before `onStart`; the same resource holds a list of event filters. `run` offers each SDL event to every filter before `InputTranslation`; if any consumes it, the action map never sees it | a loop over a usually empty list per event; the plugin depends on `native_host`, so it builds only with the native host | **chosen [user decision]** |
| B | The host pushes events into a resource and the front end reads them in the frame | the action map has already received the click when the front end decides; either input is delayed for every game (S5's timing) or the front end uses last frame's capture flags | rejected |
| C | Dear ImGui inside `native_host`, turned on by an option of `Game` | simplest, but every native game links a UI library and the two-plugin split is lost | rejected |

The strongest alternative is C, for its simplicity. A holds while there is one consumer of events with this meaning: a
second consumer with other semantics turns the hook into a proper input layer.

## 5. The design

The sketch shows the shape; names and signatures are the builder's (§7).

### 5.1 The surface and the event filters (host)

- `native_host::Surface` is a resource that `runGame` inserts before `onStart`. It holds the `SDL_Window*` and the
  `SDL_Renderer*`, and the filters. Phase 6 adds the GPU device without changing the filter contract **[author
  decision]**.
- A filter is a callback with user data, `bool(void*, const SDL_Event&)`: true when it consumed the event. `run` reads the
  `Surface` from the `World` once per frame, offers every event to every filter and withholds the event from
  `InputTranslation` when any returned true. Every filter sees every event, so the result is an OR and does not depend
  on registration order **[author decision]**.
- **Which events a filter may consume.** Mouse events and keyboard events, and only when the front end wants them
  (for ImGui, `WantCaptureMouse` and `WantCaptureKeyboard`). Quit, window close, focus lost, hidden, restored and shown
  are never withheld, so closing the window and `releaseAll` on focus loss keep working **[author decision]**.
- A key released after the front end consumed its press must still reach the action map, or the action stays pressed:
  `InputTranslation` already releases every action on focus lost, and the builder checks the release path (§7).
- The Enxame stops inserting its own `View` and reads the renderer from the `Surface` **[user decision]**, its one change
  besides turning the plugin on.

### 5.2 The `inspector` plugin

- It lists the archetypes (signature as qualified names, row count), the entities of one archetype by page, and the
  `.oly` resources, and reads and writes a field by path (`game::Assembler.stock`, `game::Inventory.slots[3].count`)
  with the types of the reflection table. The component and the resource are found by stable id; a type that is not
  reflected is not reachable.
- A write is validated before it touches memory and returns a typed error: unknown path, a path through a dead entity, a
  value that does not fit the field's type, an enum value outside its names, a write to an `entity` field. A failed write
  changes nothing.
- It keeps no copy of the world except what a listing needs. The listing is built from `World::image()`.
- **[hypothesis]** `image()` at 100 000 slots, taken at 2 Hz, is irrelevant (about 400 KB of generations). The plan's
  first task measures it. If it is not, the fallback is a light, read-only enumeration in `World`, which touches `world`
  and so brings `checkInvariants` coverage and the two reviewers (`CLAUDE.md`).
- A restore or a write by the inspector is, for phase 3's change detection, a write like any other. Phase 3 owns the
  marking (phase 2 spec §7).

### 5.3 The `inspector_imgui` plugin

- It depends on `inspector` and on `native_host`. It registers one event filter on the `Surface` and one exclusive system
  in a frame phase of its own, after `Render`, that builds the widgets, renders them and presents them through the
  `SDL_Renderer` before `run` presents the frame.
- Panels **[author decision]**: resources (a tree of fields); archetypes with their row counts; the page of entities of
  the selected archetype, with a field to type `index:generation`; the selected entity as a tree of its components'
  fields. The widget comes from the field's type: a number input for scalars, a text input for `u64` and `i64`, a combo for
  an enum, nested trees for structs and arrays, read-only text for `entity`.
- A checkbox pauses and resumes through `Engine::pause()` and `resume()`. A pause request takes effect one frame later, which
  is enough to edit.
- The listing refreshes at about 2 Hz and on a button, only while the panel is open.
- Dear ImGui is fetched at a pinned release tag in `cmake/Dependencies.cmake`, with its SDL3 and `SDL_Renderer`
  backends, only under `OLY_BUILD_NATIVE_HOST`. The tag is the builder's and is checked against SDL 3.2.30.

### 5.4 The Enxame

- The desktop Enxame adds `inspector_imgui` to its plugins and reads the renderer from the `Surface`. No scenario,
  headless run or frozen workload changes (roadmap rules 6 and 7).

### 5.5 What else changes

- `docs/`: a page for the inspector (how to turn it on, the path syntax, what it cannot do), the plugin and host pages for
  the `Surface` and the filters, `docs/reference/limits.md` (line 3 stops listing the inspector as not yet done; line 32
  keeps "no visual inspector on `web`"), `glossary.md`, `decisions.md` (Dear ImGui as the native front end; the event
  filters on the `Surface`), `cmake.md` if an option appears.
- `CHANGELOG.md` `## Unreleased`: the `Surface`, the filters, the two plugins.

## 6. Verification

| Criterion | Proof | Command |
|---|---|---|
| Row 7: the inspector edits a field of a nested struct, an array element, an enum and a `u64` with no per-component code | `inspector` plugin tests, headless, over a fixture schema | `./spur test` |
| A write that does not fit is refused and changes nothing | `inspector` tests: dead entity, out-of-range enum, `entity` field, unknown path | `./spur test` |
| The listing matches the world | `inspector` tests against `checkInvariants`'s view of a world with several archetypes | `./spur test` |
| Filters see every event; consumption is an OR independent of registration order; quit and focus are never withheld | `native_host` tests with two filters in both orders, driven with synthetic SDL events | `./spur native-games-test` |
| The front end builds and draws, and a click on it does not reach the action map | `inspector_imgui` tests with SDL's dummy driver | `./spur native-games-test`; `./spur windows-test` |
| `image()` at 100 000 slots is cheap at 2 Hz | a measurement in the plan's first task, recorded in the plan | named by the plan |
| The Enxame still runs every scenario unchanged | each scenario's `worldHash` against the values recorded in phase 2c | `./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'` |
| Boundaries: the host and `app` name no plugin and no Dear ImGui | the boundaries lint | `./spur test` (`oly.lint.boundaries`) |
| `web` still builds and passes | the TS tests | `./spur games-test` |

## 7. Left to the builder

- The names: `Surface`, the filter type and its registration call, the plugins' headers, the path syntax's edge cases
  (an `entity` index literal, array bounds).
- The Dear ImGui release tag.
- Drawing in window pixels: **[hypothesis]** the Enxame uses a letterboxed logical presentation, so the front end draws
  with logical presentation off around its own draw and restores it, and its events arrive in window coordinates because
  the filter runs before `InputTranslation`. The plan's tests include a click at a known window position.
- How the front end proves, in the dummy-driver test, that a consumed press does not leave an action pressed.
- Where the 2 Hz refresh clock comes from, as long as it is the engine's time and not wall time inside the exclusive
  system.
- The layout and the look of the panels.
