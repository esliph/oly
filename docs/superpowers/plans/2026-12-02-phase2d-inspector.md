# Phase 2d — the inspector Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A person running the desktop Enxame opens a Dear ImGui panel, picks an entity, sees its components as a tree of
fields, edits a nested struct field, an array element, an enum and a `u64`, and pauses the simulation, with no code per
component (row 7, inspector half; closes phase 2).

**Architecture:** The native host inserts a `native_host::Surface` resource (window, renderer, event filters) before
`setUpGame`, and `run` offers every SDL event to the filters before `InputTranslation`. The `inspector` plugin lists
archetypes, entities and `.oly` resources from `World::image()` and reads and writes any reflected field by path through
the reflection table. The `inspector_imgui` plugin registers one filter and one exclusive system in a frame phase after
`Render` that draws the panel over the game in window pixels. Without a `Surface` (headless), it registers nothing.

**Tech Stack:** C++20, CMake ≥ 3.25, SDL 3.2.30, Dear ImGui (SDL3 and `SDL_Renderer` backends), doctest, Google
Benchmark, Python 3 (the boundaries lint), Docker through `./spur`.

**Spec:** `docs/superpowers/specs/2026-12-02-phase2d-inspector-design.md` (called *the spec*), an addendum to
`docs/superpowers/specs/2026-11-27-phase2-reflection-plugins-design.md` §5.14 and §5.15. Plans 2a, 2b and 2c
(`plans/2026-12-01-phase2c-save-restore.md`) have landed. Their "Decisions this plan adds" still hold. Read the spec
before any task.

## Decisions this plan adds to the spec

The spec leaves these to the builder (§7) or does not cover them. Each is fixed here, so every task uses the same names.
**[author decision]** unless marked otherwise.

- **`runGame` opens the window before `setUpGame`.** The new order is `Window`, `World`, `Surface` inserted, `Engine`,
  `setUpGame`, `onStart`, `run`. Two reasons. `setUpGame` installs the plugins, and `inspector_imgui` must see the
  `Surface` at install, because a plugin that registers its phase anyway changes the headless phase order that
  `enxame.phase_order` freezes. And the `Window` must outlive the `Engine`, so that the plugin's destructor shuts down
  the ImGui renderer backend while the `SDL_Renderer` still exists. A `Window` constructor that throws now throws before
  the `World` exists. The spec only says "before `onStart`".
- **`Surface`** (`oly/native_host/surface.hpp`), a World resource:
  ```cpp
  using EventFilter = bool (*)(void* userData, const SDL_Event& event);
  using EventFilterId = uint32_t;

  class Surface {
   public:
    Surface(SDL_Window* window, SDL_Renderer* renderer) noexcept;

    SDL_Window* window() const noexcept;
    SDL_Renderer* renderer() const noexcept;

    EventFilterId addEventFilter(EventFilter filter, void* userData);
    void removeEventFilter(EventFilterId filter);
    bool offer(const SDL_Event& event);
  };
  ```
  `offer` calls every filter, in registration order, with every event, and returns true when one returned true and the
  event is *withholdable*. Only three event types are withholdable: `SDL_EVENT_KEY_DOWN`, `SDL_EVENT_MOUSE_MOTION` and
  `SDL_EVENT_MOUSE_BUTTON_DOWN`. Every release (`KEY_UP`, `MOUSE_BUTTON_UP`), quit, close, focus and visibility event
  reaches `InputTranslation` whatever the filters answer. That settles the spec's release path (§5.1, §7) in the host:
  `ActionMap::buttonUp` on a button that is not pressed does nothing (`action_map.cpp`), so delivering every release is
  always safe. Adding or removing a filter from inside a filter, or removing an unknown id, is an OLY_ASSERT naming the
  operation.
- **`run`** reads `engine.world().tryResource<Surface>()` once per frame. Each event, including the one
  `SDL_WaitEventTimeout` returns while hidden, goes to `surface->offer(event)` first and reaches `translation.apply` only
  when `offer` returned false. With no `Surface`, nothing changes.
- **`inspector`** (`plugins/inspector/native`, `oly_add_engine_plugin(NAME inspector DEPENDS core ecs app)`, no
  `.oly`). The API lives on its `Plugin`, which keeps the `Engine*` that `install` received. `install` registers
  nothing, so a headless run with the plugin is unchanged.
  ```cpp
  namespace oly::inspector {
    enum class WriteError : uint8_t { None,
                                      UnknownPath,
                                      DeadEntity,
                                      DoesNotFit,
                                      UnknownEnumValue,
                                      EntityFieldIsReadOnly };

    enum class RowKind : uint8_t { Type,
                                   Struct,
                                   Array,
                                   Value };

    struct ArchetypeSummary {
      std::vector<std::string_view> components;
      uint32_t rowCount;
    };

    struct Listing {
      std::vector<ArchetypeSummary> archetypes;
      std::vector<const core::TypeDescriptor*> resources;
    };

    struct FieldRow {
      std::string path;
      uint32_t depth;
      RowKind kind;
      core::FieldType type;
      const core::TypeDescriptor* valueType;
      std::string text;
      bool writable;
    };

    class Plugin final : public app::Plugin {
     public:
      void install(app::Engine& engine) override;

      Listing list() const;
      std::vector<ecs::Entity> page(uint32_t archetype, uint32_t first, uint32_t count) const;
      std::vector<FieldRow> componentRows(ecs::Entity entity) const;
      std::vector<FieldRow> resourceRows() const;
      WriteError write(ecs::Entity entity, std::string_view path, std::string_view text);
      WriteError writeResource(std::string_view path, std::string_view text);
    };
  }
  ```
  - `list()` takes one `World::image()`. `archetypes` follows creation order, each with `ecs::typeInfo(id).name` per
    signature entry. `resources` lists the inserted resources whose `resourceInfo(id).stableId` names a `Resource`
    descriptor of `Engine::reflection()`, in insertion order. `page` takes a fresh image: up to `count` entities of
    archetype `archetype` (creation-order index), from row `first`, in row order. An archetype or `first` out of range
    gives an empty vector.
  - **Rows.** `componentRows` covers the reflected components and tags of a live entity, in signature order (a dead
    entity gives none). `resourceRows` covers the inserted reflected resources in `list()` order. Each type opens with a
    `Type` row at depth 0 whose path is its qualified name. A tag has only that row; a non-reflected component has none.
    A struct field is a `Struct` row followed by its fields at depth + 1. An array field is an `Array` row followed by
    one row per element, `path[i]`, at depth + 1. A scalar, enum or `entity` is a `Value` row. `valueType` is the struct
    or enum descriptor and null otherwise. `type` is the field's `FieldType` (`Struct` on a `Type` row). `writable` is
    false only for `entity` values and non-`Value` rows.
  - **Path syntax.** `<qualified name>` then any sequence of `.<field>` and `[<index>]`: `game::Assembler.stock`,
    `game::Inventory.slots[3].count`. The qualified name ends at the first `.` or `[`. An index is decimal and below the
    array length. A path must end on a `Value`, or the result is `UnknownPath`.
  - **Text** (what a `Value` row shows and what `write` takes): integers in decimal; `f32`/`f64` as `std::to_chars`
    shortest round-trip; an enum as its value name, or as the decimal number when the stored value has no name; an
    entity as `index:generation`, or `null` for the null entity. `write` parses the whole text with `std::from_chars`.
    Leading or trailing characters, an integer outside the field's width, or a non-finite float are `DoesNotFit`. An
    enum name outside its values is `UnknownEnumValue`. An `entity` field is `EntityFieldIsReadOnly`.
  - **Order of checks in `write`**: dead entity (`DeadEntity`), then path (`UnknownPath`: unknown or non-reflected type,
    a component the entity lacks, an unknown field, an index out of range, a path that does not end on a value), then the
    field (`EntityFieldIsReadOnly`, `UnknownEnumValue`, `DoesNotFit`). Every check runs before the single `memcpy` of
    the field's bytes, so a failed write changes nothing. A component is found by `ecs::findComponentId(stableId)` and
    `World::tryGetById`. A resource is found by `ecs::findResourceId(stableId)` and `World::tryResourceById`, and a
    resource that is not inserted is `UnknownPath`.
- **`inspector_imgui`** (`plugins/inspector_imgui/native`, `oly_add_engine_plugin(NAME inspector_imgui DEPENDS core ecs
  app input native_host PLUGINS inspector)`, added by `plugins/CMakeLists.txt` only under `OLY_BUILD_NATIVE_HOST`, and
  linked `PRIVATE` to the ImGui target).
  ```cpp
  namespace oly::inspector_imgui {
    struct Overlay {};

    class Plugin final : public app::Plugin {
     public:
      ~Plugin() override;

      void install(app::Engine& engine) override;
    };
  }
  ```
  The ImGui context, the backends and the panel state sit behind a `std::unique_ptr` to a class in `src/`, so the
  header names no ImGui type. With no `Surface` in the World, `install` returns at once: no phase, no system, no
  resource, no ImGui context. Otherwise it creates the context with `io.IniFilename = nullptr` (no `imgui.ini` in the
  working directory), initializes `ImGui_ImplSDL3_InitForSDLRenderer` and `ImGui_ImplSDLRenderer3_Init`, adds its
  filter, inserts a resource that points to the front end, and declares
  `engine.addPhase<Overlay>(app::Frame{}).after<app::Render>()` with one exclusive system,
  `inspector_imgui.drawOverlay(ecs::World&, const app::StepInfo&)`.
- **Destruction contract** (everything that runs code while the `Engine` dies). `~Engine` destroys `inspector_imgui`
  before `inspector`, its dependency. `inspector_imgui::~Plugin` removes its filter from the `Surface`, which lives in
  the `World` and so outlives the `Engine`. It then calls `ImGui_ImplSDLRenderer3_Shutdown`, `ImGui_ImplSDL3_Shutdown`
  and `ImGui::DestroyContext`, while the renderer is still alive (the `Window` outlives the `World`). The resource that
  points to the front end stays in the `World` until `~World`; nothing reads it after the `Engine` is gone, because
  only the plugin's system and filter read it. `inspector::Plugin` has nothing to release. `Surface` calls no filter
  from its destructor.
- **The panel.** One ImGui window, "Inspector", opening at window pixel (0, 0) with size 420 × 300 (`ImGuiCond_Once`).
  From top to bottom: a "Pause" checkbox (`Engine::pause`/`resume`) and a "Refresh" button; a "Resources" tree; an
  "Archetypes" list with row counts; a page of 50 entities of the selected archetype and an `index:generation` field;
  and the selected entity as a tree of its components' rows. The widget comes from the row: `InputText` committed on Enter
  for every number (as built: `InputScalar` asserts on `EnterReturnsTrue` and clamps, which hides the refused write),
  a combo over `valueType->enumValues` for an enum, `TreeNode` for `Type`, `Struct` and `Array`, and read-only text for `entity`. A refused write shows its
  `WriteError` next to the field. Drawing happens with the renderer's logical presentation disabled, and the system
  restores the saved width, height and mode afterwards.
- **What the filter consumes.** `ImGui_ImplSDL3_ProcessEvent` sees every event. A mouse motion or button press is
  consumed when its window position lies inside the panel rectangle of the last drawn frame (the title bar alone when
  collapsed), or a popup is open, or a drag that began on the panel goes on (as built: `io.WantCaptureMouse` stays true
  one frame after a click and would swallow the next click beside the panel). A key press is consumed when `io.WantCaptureKeyboard` holds. The rectangle
  makes the decision independent of ImGui's one-frame lag on hover.
- **Refresh.** The listing and the entity page are rebuilt when `step.time` has advanced 0.5 s since the last rebuild,
  after a write, or on "Refresh", and only while the panel is not collapsed. `step.time` stops while paused, and so does
  the simulation, so a paused world is only rebuilt after a write or on the button.
- **Dear ImGui** is fetched in `cmake/Dependencies.cmake` under `OLY_BUILD_NATIVE_HOST`, at `v1.91.9b` **[hypothesis:
  the tag exists and its `backends/imgui_impl_sdl3.cpp` and `backends/imgui_impl_sdlrenderer3.cpp` build against SDL
  3.2.30 with MinGW too; Task 4 checks it]**. It is a static library `oly_imgui` (`imgui.cpp`, `imgui_draw.cpp`,
  `imgui_tables.cpp`, `imgui_widgets.cpp` and the two backends), with its include directories `SYSTEM`, linked to
  `SDL3::SDL3-static`, without `oly_warnings`.
- **Boundaries.** `tools/check_boundaries.py` gains a rule: an `#include` of an ImGui header (`imgui…` or
  `backends/imgui…`, in quotes or angle brackets) under `engine/` is a violation, "Dear ImGui is allowed only in
  plugins". The rule that the engine names no plugin already exists.
- **The `image()` budget.** Keep `World::image()` when its median at 100 000 live entities over 8 archetypes is below
  1 ms in the `release` preset: 0.2 % of the 500 ms between refreshes. Above that, stop after Task 1 and bring the
  numbers to the user. The fallback touches `world` and needs the two reviewers (spec §5.2).

## Global Constraints

- Toolchain only through `./spur` from Git Bash; no `docker compose build`; no compiler on the host.
- `-Wall -Wextra -Wpedantic -Werror` on every oly target (`oly_warnings`); Dear ImGui is a `SYSTEM` dependency without it.
- `engine/` never depends on `plugins/` and never includes Dear ImGui; a plugin includes only public headers of the
  modules and plugins it declares; game names never in `plugins/`; game names in tests only under
  `engine/testing/fixture/`.
- SDL stays at `release-3.2.30`; Dear ImGui is pinned at one release tag.
- Every public API change updates `docs/` and `CHANGELOG.md` `## Unreleased` in the same commit, following
  `docs/reference/contributor/docs-style.md`.
- No scenario, headless run, frozen workload or `enxame.hash.*` value changes (roadmap rules 6 and 7); if one does, stop
  and report.
- New tests follow the `add-test-case` skill: wired in `tests/CMakeLists.txt` and seen running (case count), and
  `CHECK_INVARIANTS(world)` after each structural operation in a test that builds a `World`.
- Format with `./spur format <files>` before each commit; `./spur format-check` passes.
- Code style: `docs/reference/contributor/code-style.md` (attributes first in a class, full names, braces everywhere,
  comments only for the why).
- Commits in English, conventional (`feat(native_host): …`), ending with the attribution line the session gives.

## Review Focus

- **A release after the filter started consuming.** The game got the press of W, then the user clicks into a text
  field and releases W. The action must not stay held. Task 2 pins it (`KEY_UP` with a consuming filter).
- **A headless run with `inspector_imgui` in `PLUGINS`.** It must add no phase, system or resource, or
  `enxame.phase_order` and the hashes move. Task 5 pins it (no `Surface`, no system); Task 6 runs the Enxame suite.
- **`imgui.ini` written into the working directory** by a test or by the game. Task 5 checks that no `imgui.ini` exists
  after frames.
- **Text a person types that almost fits**: `256` into a `u8`, `-1` into a `u16`, `5 ` with a trailing space, `1.5`
  into an integer, `nan` into an `f32`. Each must be refused and leave the bytes as they were. Task 3 pins each.
- **The game's letterbox after the panel draws.** The overlay disables logical presentation; if it does not restore it,
  the next frame draws the game unscaled. Task 5 checks that `SDL_GetRenderLogicalPresentation` returns the game's
  values after a frame.

## Measurements

Task 1 writes the numbers here: the machine, the preset, and the median and spread of `BM_WorldImage` at 100 000
entities.

- Machine: AMD Ryzen 5 5600GT (12 threads), Docker container capped at 4 CPUs, GCC, 2026-12-02.
- Preset: `release` configured with `-DOLY_WERROR=OFF`. With `OLY_WERROR` on, the preset does not build: it sets
  `OLY_ENABLE_ASSERTS=0`, so `existingName` in `core/src/id_registry.cpp:10` and `taken` in `ecs/src/component.cpp:49`
  are unused variables. That predates this plan and is outside it.
- `BM_WorldImage/100000`: median 26.6 µs, mean 27.0 µs, standard deviation 1.48 µs (cv 5.5 %), 10 repetitions. At 1 000
  entities: median 0.538 µs.
- Decision: 26.6 µs is far below the 1 ms budget (0.005 % of 500 ms). `World::image()` stays; Tasks 3 and 5 go ahead.

---

### Task 1: Measure `World::image()` at 100 000 entities

**Files:**
- Create: `engine/runtime/ecs/bench/snapshot.cpp`
- Modify: `engine/runtime/ecs/bench/CMakeLists.txt`
- Modify: `docs/superpowers/plans/2026-12-02-phase2d-inspector.md` (section "Measurements")

**Interfaces:**
- Consumes: `World::image() const`, `bench/common.hpp` (`Component<N>`).
- Produces: the go/no-go for Tasks 3 and 5 (Decisions, "The `image()` budget").

- [ ] **Step 1: Write the benchmark.** `BM_WorldImage` spawns `state.range(0)` entities spread round-robin over 8
  archetypes (`Component<0>` plus one of `Component<1..8>`), destroys every tenth so the free list is not empty, then
  times `benchmark::DoNotOptimize(world.image())` in the loop. Register it with
  `BENCHMARK(BM_WorldImage)->Arg(1000)->Arg(100000)->Unit(benchmark::kMicrosecond);` and add
  `oly_add_bench(MODULE ecs NAME snapshot SOURCES snapshot.cpp)`.

- [ ] **Step 2: Build and run in `release`.**

Run: `PRESET=release ./spur build && ./spur dev build/release/bench/ecs_bench_snapshot --benchmark_repetitions=10 --benchmark_report_aggregates_only=true`
Expected: a `BM_WorldImage/100000_median` line.

- [ ] **Step 3: Record and decide.** Write the machine, the median and the standard deviation under "Measurements". If
  the median is 1 ms or more, stop and report to the user; Tasks 3 and 5 wait.

- [ ] **Step 4: Commit.**

```bash
git add engine/runtime/ecs/bench/snapshot.cpp engine/runtime/ecs/bench/CMakeLists.txt docs/superpowers/plans/2026-12-02-phase2d-inspector.md
git commit -m "bench(ecs): measure World::image at 100k entities"
```

---

### Task 2: The `Surface` and the event filters (host)

**Files:**
- Create: `engine/environments/native/host/include/oly/native_host/surface.hpp`, `engine/environments/native/host/src/surface.cpp`
- Modify: `engine/environments/native/host/src/run.cpp` (`applyPendingEvents`, `run`)
- Modify: `engine/environments/native/host/src/game.cpp` (`runGame` order)
- Create: `engine/environments/native/host/tests/surface.cpp`
- Modify: `engine/environments/native/host/tests/CMakeLists.txt`, `engine/environments/native/host/tests/game.cpp`
- Modify: `docs/reference/native-host.md` (new section "The surface", the `runGame` order), `docs/reference/glossary.md` (surface, event filter), `docs/explanation/architecture/decisions.md` (event filters on the `Surface`, approach A of the spec, and why B and C lost), `CHANGELOG.md`

**Interfaces:**
- Consumes: `Window::window()`, `Window::renderer()`, `World::insertResource`, `World::tryResource<T>()`.
- Produces: `oly::native_host::Surface`, `EventFilter`, `EventFilterId`, as in Decisions; `runGame` inserts the
  `Surface` before `setUpGame`.

- [ ] **Step 1: Write the failing tests** in `tests/surface.cpp` (new suite; register it with
  `oly_add_test(MODULE native_host NAME surface SOURCES surface.cpp)` and `SDL_VIDEO_DRIVER=dummy`, like `input`). Use
  a filter that counts calls and returns a flag from its `userData`:

```cpp
TEST_CASE("every filter sees every event and consumption is an OR, in both registration orders") {
  Probe counting{false};
  Probe consuming{true};
  Surface surface(nullptr, nullptr);

  SUBCASE("counting first") {
    surface.addEventFilter(&probe, &counting);
    surface.addEventFilter(&probe, &consuming);
  }
  SUBCASE("consuming first") {
    surface.addEventFilter(&probe, &consuming);
    surface.addEventFilter(&probe, &counting);
  }

  const bool consumed = surface.offer(keyEvent(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_W));

  CHECK(consumed);
  CHECK(counting.calls == 1);
  CHECK(consuming.calls == 1);
}
```

  The other cases, each with its assertions:
  - "a filter that consumes nothing lets the event through": `offer` is false for a key press.
  - "releases, quit, close, focus and visibility events are never withheld": a consuming filter, then for each of
    `KEY_UP`, `MOUSE_BUTTON_UP`, `QUIT`, `WINDOW_CLOSE_REQUESTED`, `WINDOW_FOCUS_LOST`, `WINDOW_HIDDEN`,
    `WINDOW_SHOWN`, `WINDOW_RESTORED`: `CHECK_FALSE(surface.offer(event))`, and the filter's call count grows by one.
  - "a removed filter is not offered events": add two, remove the first, offer, first count 0, second 1.
  - "run withholds a consumed press from the action map": a `World`, an `Engine` with action `fire` bound to `Key::W`,
    a `Window{{"test", 320, 200}}`, and the inserted `Surface` with a consuming filter. `SDL_PushEvent` a W key-down
    with the window id, then `run(engine, window, {.maxFrames = 2})`, then `engine.actions().capture()`:
    `CHECK_FALSE(button(fire).held)`. The same with a filter that consumes nothing: `CHECK(button(fire).held)`.
  - "a release after a delivered press reaches the action map while a filter consumes": push W down, run 2 frames
    with no filter, `REQUIRE` held; add a consuming filter, push W up, run 2 frames: `CHECK_FALSE` held.

  In `tests/game.cpp`, extend `Probe` so that `setUpGame` records whether the `World` holds a `Surface` whose
  `window()` is not null, and assert it in the `--frames 3` case: `CHECK(Probe::surfaceAtSetUp)`.

  `run` calls `engine.frame` with the wall clock when `frameSeconds` is 0. Use that in these tests, because a second
  `run` with a fixed `frameSeconds` restarts at 0 and `frame` asserts on time going backwards.

- [ ] **Step 2: Run them and see them fail.**

Run: `./spur native-games-test -R '^native_host\.(surface|game)'`
Expected: build error (`surface.hpp` missing), then, once the header compiles, the `run` and `game` cases fail.

- [ ] **Step 3: Implement** `Surface` in `surface.hpp`/`surface.cpp` as in Decisions. The data members are `window_`,
  `renderer_`, a vector of `{EventFilterId, EventFilter, void* userData}`, the next id and an `offering_` flag for the
  reentrancy assert. `offer` calls every filter, then returns `consumed && withholdable(event)`. Change
  `applyPendingEvents` to take `Surface*` and skip `translation.apply` when `surface != nullptr && surface->offer(event)`,
  in both the wait and the poll paths. Have `run` read the `Surface` once per loop iteration. Reorder `runGame` as in
  Decisions.

- [ ] **Step 4: Run the host tests.**

Run: `./spur native-games-test -R '^native_host\.'`
Expected: all pass; the `surface` suite reports its 6 cases.

- [ ] **Step 5: Docs and changelog.** In `native-host.md`, add a `Surface` section (what it holds, `offer`'s rule, the
  withholdable events, the reentrancy assert) and the new `runGame` order. Add the glossary entries and the decision.
  Add to `CHANGELOG.md` `## Unreleased`: the `Surface`, the filters, and the changed `runGame` order (the window opens
  before `setUpGame`; a plugin can find the `Surface` at install).

- [ ] **Step 6: Format and commit.**

```bash
./spur format engine/environments/native/host/include/oly/native_host/surface.hpp engine/environments/native/host/src/surface.cpp engine/environments/native/host/src/run.cpp engine/environments/native/host/src/game.cpp engine/environments/native/host/tests/surface.cpp engine/environments/native/host/tests/game.cpp
git add engine/environments/native/host docs/reference/native-host.md docs/reference/glossary.md docs/explanation/architecture/decisions.md CHANGELOG.md
git commit -m "feat(native_host): offer SDL events to filters on a Surface resource before the action map"
```

---

### Task 3: The `inspector` plugin

**Files:**
- Create: `plugins/inspector/native/CMakeLists.txt`, `plugins/inspector/native/include/oly/inspector/plugin.hpp`, `plugins/inspector/native/src/plugin.cpp` (listing, rows), `plugins/inspector/native/src/path.cpp` and `src/path.hpp` (path parsing and resolution), `plugins/inspector/native/src/text.cpp` and `src/text.hpp` (value to text and text to bytes)
- Modify: `plugins/CMakeLists.txt` (`add_subdirectory(inspector/native)`, unconditional)
- Create: `engine/testing/fixture/plugins/inspector/CMakeLists.txt`, `inspector.oly`, `inspector_test.cpp`
- Modify: `engine/testing/CMakeLists.txt` (native branch: `add_subdirectory(fixture/plugins/inspector)`; web branch: `oly_register_target(OLY_GAMES inspector_fixture_game ${CMAKE_CURRENT_SOURCE_DIR}/fixture/plugins/inspector core ecs app input inspector)`)
- Create: `docs/reference/cpp/inspector.md`; Modify: `docs/README.md` (index link), `docs/reference/glossary.md` (field path), `CHANGELOG.md`

**Interfaces:**
- Consumes: `Engine::reflection()`, `World::image()`, `World::insertedResources()`, `World::tryGetById`,
  `World::tryResourceById`, `World::isAlive`, `ecs::findComponentId`, `ecs::findResourceId`, `ecs::typeInfo`,
  `ecs::resourceInfo`, `core::findTypeDescriptor`.
- Produces: `oly::inspector::Plugin`, `Listing`, `ArchetypeSummary`, `FieldRow`, `RowKind`, `WriteError`, as in
  Decisions; the path syntax and the text formats.

- [ ] **Step 1: The fixture schema** `inspector.oly`:

```
enum Mood { calm, angry, bored }
struct Slot { item: u16, count: u8 }
component Inventory { slots: [Slot; 4], mood: Mood, serial: u64, owner: entity, weight: f32, depth: i8 }
component Marker { value: i32 }
tag Sealed
resource Ledger { total: u64, last: Slot }
```

  Its `CMakeLists.txt` follows `fixture/plugins/saves`: `oly_add_engine_test_game(inspector_fixture_game ENVIRONMENT
  native SCHEMA … SOURCES inspector_test.cpp DEPENDS core ecs app input PLUGINS inspector)`, linked to
  `oly_doctest_main`, with `add_test(NAME fixture.inspector COMMAND inspector_fixture_game)`. A `Rig` holds a `World`
  and an `Engine` and calls `oly::app::setUpGame(engine)`. `Plain { int x; }` is a C++ component outside the schema.

- [ ] **Step 2: Write the failing tests** in `inspector_test.cpp`. Values derive from the index. Run
  `CHECK_INVARIANTS(rig.world)` after each structural operation. The row-7 case:

```cpp
TEST_CASE("a write changes a nested struct field, an array element, an enum and a u64 through the reflection table") {
  Rig rig;
  const Entity entity = rig.world.spawn(game::Inventory{}, game::Marker{7});
  CHECK_INVARIANTS(rig.world);
  oly::inspector::Plugin& inspector = rig.engine.plugin<oly::inspector::Plugin>();

  const WriteError count = inspector.write(entity, "game::Inventory.slots[3].count", "9");
  const WriteError item = inspector.write(entity, "game::Inventory.slots[0].item", "65535");
  const WriteError mood = inspector.write(entity, "game::Inventory.mood", "bored");
  const WriteError serial = inspector.write(entity, "game::Inventory.serial", "18446744073709551615");

  CHECK(count == WriteError::None);
  CHECK(item == WriteError::None);
  CHECK(mood == WriteError::None);
  CHECK(serial == WriteError::None);
  const game::Inventory& inventory = rig.world.get<game::Inventory>(entity);
  CHECK(inventory.slots[3].count == 9);
  CHECK(inventory.slots[0].item == 65535);
  CHECK(inventory.mood == game::Mood::bored);
  CHECK(inventory.serial == UINT64_MAX);
  CHECK(rig.world.get<game::Marker>(entity).value == 7);
}
```

  The other cases, each with its assertions:
  - "list names every archetype with its row count in creation order": spawn 3 `Inventory`, 2 `Inventory`+`Sealed`
    and 1 `Marker`, then destroy one `Inventory`. Find each archetype by its `components` (`{"game::Inventory"}`,
    `{"game::Inventory", "game::Sealed"}` in signature order, `{"game::Marker"}`) and check the counts 2, 2, 1. The sum
    of `rowCount` equals the number of live entities, and `archetypes[0]` is the empty archetype with 0 rows.
  - "list names only the inserted reflected resources": insert `game::Ledger` and a C++ `struct Settings { int a; }`;
    `resources` has size 1 and `resources[0]->qualifiedName == "game::Ledger"`. Without `Ledger` inserted, it is empty.
  - "page returns the entities of an archetype in row order, clipped": with 3 entities in one archetype, `page(i, 1,
    10)` holds the second and third in spawn order; `page(i, 3, 10)` and `page(9999, 0, 10)` are empty.
  - "componentRows flattens a component into rows": for an `Inventory` with `slots[2].count = 7`, `mood = angry`,
    `owner = other` and `weight = 1.5f`, plus `Sealed` and `Plain`. The rows include `{"game::Inventory", 0, Type}`,
    `{"game::Inventory.slots", 1, Array}`, `{"game::Inventory.slots[2]", 2, Struct}`,
    `{"game::Inventory.slots[2].count", 3, Value, text "7", writable}`, `{"game::Inventory.mood", 1, Value, text
    "angry", valueType the Mood descriptor}`, `{"game::Inventory.owner", text "<index>:<generation>" of other,
    writable false}`, `{"game::Inventory.weight", text "1.5"}`, and `{"game::Sealed", 0, Type}` with no row after it at
    depth 1. No row's path starts with the name of `Plain`. A dead entity gives an empty vector.
  - "writeResource changes a field of an inserted resource": `writeResource("game::Ledger.last.count", "200")`, then
    `world.resource<game::Ledger>().last.count == 200`. `writeResource("game::Ledger.total", "1")` with no `Ledger`
    inserted is `UnknownPath`.
  - "a refused write names its reason and changes nothing": take a byte copy of the `Inventory` before each write and
    compare it after (`std::memcmp == 0`). Use a table of `{path, text, expected}`:
    `{"game::Nothing.x", "1", UnknownPath}`, `{"game::Inventory.nothing", "1", UnknownPath}`,
    `{"game::Inventory.slots[4].count", "1", UnknownPath}`, `{"game::Inventory.slots[2]", "1", UnknownPath}`,
    `{"game::Marker.value", "1", UnknownPath}` (on an entity without `Marker`), `{"game::Sealed", "1", UnknownPath}`,
    `{"Plain.x", "1", UnknownPath}`, `{"game::Inventory.slots[0].count", "256", DoesNotFit}`,
    `{"game::Inventory.slots[0].item", "-1", DoesNotFit}`, `{"game::Inventory.slots[0].count", "5 ", DoesNotFit}`,
    `{"game::Inventory.depth", "1.5", DoesNotFit}`, `{"game::Inventory.depth", "-129", DoesNotFit}`,
    `{"game::Inventory.weight", "nan", DoesNotFit}`, `{"game::Inventory.mood", "sleepy", UnknownEnumValue}`,
    `{"game::Inventory.owner", "0:0", EntityFieldIsReadOnly}`.
    A destroyed entity with a valid path is `DeadEntity`.

- [ ] **Step 3: Run them and see them fail.**

Run: `./spur test -R '^fixture\.inspector$'`
Expected: build error (`oly/inspector/plugin.hpp` missing).

- [ ] **Step 4: Implement** the plugin as in Decisions. `path.hpp` (private to `src/`) exposes
  `std::optional<ResolvedField> resolve(std::span<const core::TypeDescriptor> table, const core::TypeDescriptor& type,
  std::string_view fieldPath)`. Here `ResolvedField { uint32_t offset; core::FieldType type; const
  core::TypeDescriptor* valueType; }`, and `fieldPath` is the part after the qualified name. `text.hpp` exposes
  `std::string formatValue(const std::byte* field, core::FieldType type, const core::TypeDescriptor* valueType)` and
  `WriteError parseValue(std::string_view text, core::FieldType type, const core::TypeDescriptor* valueType,
  std::span<std::byte> out)`. `parseValue` writes `out` only on `None`, and the caller copies `out` to memory only
  then. An enum's storage width is `valueType->size`.

- [ ] **Step 5: Run them.**

Run: `./spur test -R '^fixture\.inspector$'`
Expected: PASS, with the doctest summary showing every case of the file.

- [ ] **Step 6: Docs and changelog.** `docs/reference/cpp/inspector.md` covers turning it on (`PLUGINS inspector`, or
  `inspector_imgui`, which brings it), the `Plugin` API, the path syntax with the two spec examples, the text formats,
  each `WriteError`, and what it cannot do: no state machines, events, tasks or action map; `entity` fields are
  read-only; only reflected types; native only. Add it to the `docs/README.md` index and add the glossary entry. Add
  the plugin to `CHANGELOG.md`.

- [ ] **Step 7: Format, check the boundaries, commit.**

```bash
./spur format plugins/inspector/native/include/oly/inspector/plugin.hpp plugins/inspector/native/src/*.cpp plugins/inspector/native/src/*.hpp engine/testing/fixture/plugins/inspector/inspector_test.cpp
./spur test -R '^oly\.lint\.'
git add plugins/inspector plugins/CMakeLists.txt engine/testing/fixture/plugins/inspector engine/testing/CMakeLists.txt docs/reference/cpp/inspector.md docs/README.md docs/reference/glossary.md CHANGELOG.md
git commit -m "feat(inspector): list the world and read and write any reflected field by path"
```

---

### Task 4: Dear ImGui as a native dependency, and the boundaries rule

**Files:**
- Modify: `cmake/Dependencies.cmake` (inside `if(OLY_BUILD_NATIVE_HOST)`, after SDL)
- Modify: `tools/check_boundaries.py`, `tools/test_check_boundaries.py`

**Interfaces:**
- Consumes: `SDL3::SDL3-static`.
- Produces: the CMake target `oly_imgui` (headers `imgui.h`, `backends/imgui_impl_sdl3.h`,
  `backends/imgui_impl_sdlrenderer3.h`); the lint message `Dear ImGui is allowed only in plugins`.

- [ ] **Step 1: Write the failing lint tests** in `test_check_boundaries.py`, in the style of
  `test_emscripten_in_runtime_fails`:
  - `test_imgui_in_engine_fails`: `engine/environments/native/host/src/x.cpp` holding `#include <imgui.h>\n` gives
    exit 1 and `engine/environments/native/host/src/x.cpp:1: Dear ImGui is allowed only in plugins`.
  - `test_imgui_backend_in_runtime_fails`: `engine/runtime/app/src/x.cpp` holding `#include "backends/imgui_impl_sdl3.h"\n`
    gives exit 1.
  - `test_imgui_in_plugin_passes`: `plugins/inspector_imgui/native/src/x.cpp` holding `#include <imgui.h>\n`, with the
    plugin in the manifest, gives exit 0.

- [ ] **Step 2: Run them and see two fail.**

Run: `./spur test -R '^oly\.lint\.boundaries'`
Expected: the two `_fails` tests fail (exit 0, no message).

- [ ] **Step 3: Implement the rule** in `check_cpp_file` with a pattern
  `^\s*#\s*include\s*[<"](?:backends/)?imgui[^">]*[">]`, which applies when `relative_path` starts with `engine/`.

- [ ] **Step 4: Fetch and build Dear ImGui.** Add the `FetchContent_Declare(imgui GIT_REPOSITORY
  https://github.com/ocornut/imgui.git GIT_TAG v1.91.9b GIT_SHALLOW TRUE SYSTEM)` and `FetchContent_MakeAvailable(imgui)`.
  Imgui has no `CMakeLists.txt`, so this only populates. Then add the `oly_imgui` library as in Decisions. It is part
  of `ALL`, so building a native preset compiles it with no consumer yet.

Run: `./spur native-games-test -R '^oly\.lint\.' && ./spur windows-test -R '^oly\.lint\.'`
Expected: both presets build (`oly_imgui` among the targets) and the lint tests pass. If the tag does not exist or a backend does not compile against SDL 3.2.30, take the
newest `v1.91.x` tag that does, write it into Decisions, and say so in the commit body.

- [ ] **Step 5: Commit.**

```bash
git add cmake/Dependencies.cmake tools/check_boundaries.py tools/test_check_boundaries.py
git commit -m "build: fetch Dear ImGui for the native host and keep it out of the engine"
```

---

### Task 5: The `inspector_imgui` plugin

**Files:**
- Create: `plugins/inspector_imgui/native/CMakeLists.txt`, `include/oly/inspector_imgui/plugin.hpp`, `src/plugin.cpp` (install, destructor, filter), `src/frontend.cpp` and `src/frontend.hpp` (context, panel state, drawing), `src/widgets.cpp` and `src/widgets.hpp` (one widget per `FieldRow`)
- Modify: `plugins/CMakeLists.txt` (`if(OLY_BUILD_NATIVE_HOST) add_subdirectory(inspector_imgui/native) endif()`)
- Create: `plugins/inspector_imgui/native/tests/CMakeLists.txt`, `plugins/inspector_imgui/native/tests/overlay.cpp`
- Modify: `docs/reference/cpp/inspector.md` (section "The panel"), `docs/explanation/architecture/decisions.md` (Dear ImGui as the native front end), `docs/reference/glossary.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: `native_host::Surface` (Task 2); `inspector::Plugin`, `FieldRow`, `RowKind`, `WriteError` (Task 3);
  `oly_imgui` (Task 4); `Engine::pause`, `resume`, `paused`, `addPhase`, `addSystem`.
- Produces: `oly::inspector_imgui::Plugin`, the phase `oly::inspector_imgui::Overlay`, the system
  `inspector_imgui.drawOverlay`.

- [ ] **Step 1: Write the failing tests** in `tests/overlay.cpp`
  (`oly_add_test(MODULE inspector_imgui NAME overlay SOURCES overlay.cpp)`, `SDL_VIDEO_DRIVER=dummy`). A `Session` is
  built in this order: `Window{{"overlay", 800, 400}}`, `World`, the inserted `Surface`, `Engine`. Then
  `SDL_SetRenderLogicalPresentation(renderer, 400, 400, LETTERBOX)`, so the logical area spans window x 200..600. It
  binds `fire` to `MouseButton::Left`, installs `inspector::Plugin` then `inspector_imgui::Plugin`, and drives frames
  with `run(engine, window, {.maxFrames = 3})` (wall clock). It reads the action with `engine.actions().capture()`.
  Helpers push a motion and a button event at a window position with the window id.

```cpp
TEST_CASE("a click on the panel does not reach the action map, a click beside it does") {
  Session session;
  session.frames(3);

  session.click(300.0f, 20.0f);
  session.frames(2);
  const bool heldAfterPanelClick = session.held(session.fire);
  session.release(300.0f, 20.0f);
  session.frames(2);

  session.click(550.0f, 350.0f);
  session.frames(2);

  CHECK_FALSE(heldAfterPanelClick);
  CHECK(session.held(session.fire));
}
```

  The other cases, each with its assertions:
  - "a press outside released over the panel leaves nothing held": click at (550, 350), move to (300, 20), release
    there, run 2 frames: `CHECK_FALSE(held)`.
  - "the panel draws in window pixels": a test frame phase after `Overlay` disables logical presentation and reads
    pixels with `SDL_RenderReadPixels`. Window (20, 20), inside the panel and in the left letterbox bar, is not the
    clear color. Window (20, 350), in the bar below the panel, is the clear color.
  - "the game's logical presentation survives the overlay": after 3 frames, `SDL_GetRenderLogicalPresentation` gives
    400, 400, `SDL_LOGICAL_PRESENTATION_LETTERBOX`.
  - "no imgui.ini is written": after 3 frames, `CHECK_FALSE(std::filesystem::exists("imgui.ini"))` (ctest runs in the
    build directory).
  - "without a Surface the plugin registers nothing": a `World` and an `Engine` with no `Surface`. Install both
    plugins, `setTimingEnabled(true)`, run 2 frames with `engine.frame`. No `systemTimings()` entry is named
    `inspector_imgui.drawOverlay`, and `world.insertedResources()` has the size it had before the installs.
  - "destroying the Engine removes the filter": build the `Session`, destroy its `Engine` (hold it in a
    `std::optional`), then offer a motion event at (300, 20) to the `Surface`. `offer` returns false, and ASan reports
    nothing.

- [ ] **Step 2: Run them and see them fail.**

Run: `./spur native-games-test -R '^inspector_imgui\.'`
Expected: build error (`oly/inspector_imgui/plugin.hpp` missing).

- [ ] **Step 3: Implement** the plugin as in Decisions ("`inspector_imgui`", "Destruction contract", "The panel",
  "What the filter consumes", "Refresh"). `install` reaches `inspector` with `engine.plugin<oly::inspector::Plugin>()`.
  The filter and the system call `ImGui::SetCurrentContext` with the plugin's context first. The system:
  `ImGui_ImplSDLRenderer3_NewFrame`, `ImGui_ImplSDL3_NewFrame`, `ImGui::NewFrame`, the panel, `ImGui::Render`, save
  the logical presentation, disable it, `ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer)`, and
  restore it. The panel rectangle for the filter is taken between `Begin` and `End`.

- [ ] **Step 4: Run them.**

Run: `./spur native-games-test -R '^inspector_imgui\.'`
Expected: PASS, 7 cases.

- [ ] **Step 5: Run the native suites and the Windows build.**

Run: `./spur native-games-test && ./spur windows-test`
Expected: both green.

- [ ] **Step 6: Docs and changelog.** In `inspector.md`, the section "The panel": `PLUGINS inspector_imgui` on a
  native game, what each part of the panel does, that a click on it does not reach the game, that pause takes effect
  from the next fixed step, the 2 Hz refresh, and that headless runs ignore it. Add the decision (Dear ImGui over
  `SDL_Renderer`, approach C rejected), the glossary entry, and the `CHANGELOG.md` entry.

- [ ] **Step 7: Format and commit.**

```bash
./spur format plugins/inspector_imgui/native/include/oly/inspector_imgui/plugin.hpp plugins/inspector_imgui/native/src/*.cpp plugins/inspector_imgui/native/src/*.hpp plugins/inspector_imgui/native/tests/overlay.cpp
git add plugins/inspector_imgui plugins/CMakeLists.txt docs/reference/cpp/inspector.md docs/explanation/architecture/decisions.md docs/reference/glossary.md CHANGELOG.md
git commit -m "feat(inspector_imgui): a Dear ImGui panel that inspects and edits the world on the desktop host"
```

---

### Task 6: The desktop Enxame turns the inspector on, and phase 2 closes

**Files:**
- Modify: `games/enxame/desktop/window_game.hpp` (remove `View`), `games/enxame/desktop/window_game.cpp` (`drawTagged`, `drawMap`, `drawEntities` take `oly::app::Res<const oly::native_host::Surface>` and use `surface->renderer()`; `onStart` inserts nothing)
- Modify: `games/enxame/cmake/game.cmake` (`PLUGINS physics2d camera2d waves railgun inspector_imgui`)
- Modify: `docs/reference/limits.md` (line 3 drops "the in-game inspector (phase 2)"; line 32 stays), `docs/superpowers/plans/2026-12-02-phase2d-inspector.md` (results)

**Interfaces:**
- Consumes: `native_host::Surface::renderer()`; `inspector_imgui` (Task 5).
- Produces: nothing for another task.

- [ ] **Step 1: Make the change.** Replace `Res<View>` with `Res<const oly::native_host::Surface>` in the two drawing
  systems and `const View&` with `SDL_Renderer*` in `drawTagged`. Remove `View` and its `insertResource`. Add
  `inspector_imgui` to `PLUGINS`.

- [ ] **Step 2: Run the Enxame suite, the hashes included.**

Run: `./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'`
Expected: every test passes, including `enxame.headless` (the desktop path for 120 frames on the dummy driver, now
with the panel), `enxame.phase_order` (no new phase in headless) and every `enxame.hash.*` and `enxame.save.*` at its
recorded value. If a hash moves, stop and report: rule 7 needs the user.

- [ ] **Step 3: Run every suite the spec names (§6).**

Run: `./spur test && ./spur native-games-test && ./spur windows-test && ./spur games-test && ./spur format-check`
Expected: all green; `oly.lint.boundaries` among them.

- [ ] **Step 4: `limits.md`** line 3: the list of "Not yet" no longer names the in-game inspector. Keep line 32.

- [ ] **Step 5: Commit.**

```bash
git add games/enxame/desktop/window_game.hpp games/enxame/desktop/window_game.cpp games/enxame/cmake/game.cmake docs/reference/limits.md
git commit -m "feat(enxame): turn the inspector on in the desktop game"
```

- [ ] **Step 6: Hand the manual check to the user.** No test opens a real window (limits.md). Ask the user to open
  the desktop Enxame, either the Windows build on Windows or a Linux build. In it, they select an archetype
  and an entity, edit an `Assembler` field and a resource, pause and resume, and check that a click on the panel does
  not fire the railgun. Record the answer in this plan.
