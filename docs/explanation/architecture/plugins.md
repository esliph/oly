# Plugins

[Docs](../../README.md#explanation) · [Oly architecture](README.md)

Code in `engine/runtime/app/include/oly/app/{plugin,game}.hpp`, `cmake/OlyPlugin.cmake`, `cmake/OlyGame.cmake`, `engine/schema/codegen/src/merge.cpp` and `plugins/`. Spec: `docs/superpowers/specs/2026-11-16-plugins-design.md`. Why plugins exist and who owns what: [Plugins](../plugins.md). What each engine plugin offers: [Plugins](../../reference/plugins/README.md). The CMake calls: [CMake](../../reference/cmake.md).

A plugin is engine-level functionality compiled with the core: an optional `.oly`, systems, handlers, hooks and observers, and the resources they keep. The core never depends on a plugin. This page says how the mechanism is built and how each plugin of `plugins/` works inside.

## Parts

A plugin has up to three parts. Only the C++ part is built today.

| Part | Contents | Built |
|---|---|---|
| C++ | data (`.oly`), systems, handlers, hooks, observers, public C++ functions | yes |
| C API | functions exported to clients, per batch or per system | no: shape only |
| TS package `@oly/<plugin>` | wrappers of the C API part and pure-TS helpers | no: shape only |

The C API and TS parts get build support with the first plugin that needs them. The reason for their shape is in [Web boundary](../web-boundary.md).

## Install

- `oly::app::Plugin` (`oly/app/plugin.hpp`) is a base class with a virtual destructor and `virtual void install(Engine&) = 0`. `installPlugin<P>()` checks with `static_assert` that `P` derives from it and is default constructible, so the `Engine` can build it with no arguments.
- Each plugin type gets a dense per-process key (`pluginKey<P>()`), the same pattern as `eventKey<T>()`. `plugin<P>()` walks the installed list; it is a cold path.
- `install` registers the plugin's systems, handlers, hooks and observers, and inserts its resources. A plugin installed earlier is reachable from `install` through `plugin<Q>()`, which is one reason the install order follows dependencies.
- No game code installs a plugin: the generated `setUpGame` does ([The build](#the-build)). A plugin with no `plugin.hpp` has no install: `setUpGame` neither includes nor installs it, and the plugin only declares types.
- The `Engine`'s destructor discards the pending tasks, then destroys the plugins in reverse install order ([app.md](app.md#plugins-and-setupgame)). A plugin's destructor removes the observers its `install` registered (`World::removeObserver`), because the `World` outlives the `Engine` (`OlyEngine` and a native `main` declare it first).

## Engine plugins and public plugins

- An **engine plugin** (`oly_add_engine_plugin`) lives in `plugins/` or `engine/testing/fixture/plugins/`. Its C++ namespace is `oly::<name>`, its target `oly_<name>` with the alias `oly::<name>`, and with a `plugin.hpp` it must have `src/*.cpp` defining `oly::<name>::Plugin`; with neither it is an `INTERFACE` library, like `shapes2d`.
- A **public plugin** (`oly_add_plugin`) is a game's own or a third party's, in the namespace `<name>`. With no `src/*.cpp` it is an `INTERFACE` library: a schema and headers, nothing to install.
- A plugin's name matches `[a-z][a-z0-9_]*` and is not `game`, `app` or `oly`. The schema's qualified names never carry `oly::`, so a plugin's stable ids do not depend on its kind.

## Phases

Plugins install before the game registers its systems, so the engine never orders systems by registration or install order; a plugin that must run after the game's `Update` declares a phase after it ([Plugins](../plugins.md#order-never-depends-on-install-order)).

- `addPhase<P>(FixedStep{})` declares a phase, and `.after<Update>()` / `.before<UpdateAfter>()` place it. `phase<P>()` adds constraints to a phase another plugin declares, even before that plugin declares it.
- The phases the engine plugins declare:

| Plugin | Phase | Schedule | Placed |
|---|---|---|---|
| `essentials2d`, `essentials3d` | `Propagation` | fixed step | after `Update`, before `UpdateAfter` |
| `physics2d` | `Physics` | fixed step | after `Update`, before `essentials2d::Propagation` |
| `physics2d` | `Collision` | fixed step | after `essentials2d::Propagation`, before `UpdateAfter` |
| `render2d` | `CollectAtlases` | extraction | after `Extract` |
| `inspector_imgui` | `Panel` | extraction | after `render2d::CollectAtlases`; only with a `native_host::Window` frame resource |
| `inspector_imgui` | `Overlay` | frame | after `Render`; only with a `native_host::Window` frame resource |

- The C API and the TS client order script systems with `olyEngineOrderSystems`, and against the system of a plugin, by its name, with `olyEngineOrderSystemByName`; a script system is exclusive ([capi.md](capi.md)).

## The schema of a plugin

`oly-schema` takes each plugin's `.oly` with `--engine-plugin <name>=<file>` or `--plugin <name>=<file>`, in install order, and merges them between `app.oly` and the game's file ([schema-and-codegen.md](schema-and-codegen.md#the-merge)).

- **One namespace per file.** A plugin's declarations live in the namespace of its name, so two plugins and a game may each declare a `Body` or a `Position`. The corpus case `ok_same_name_in_plugin_and_game` checks it, and the fixture game `namespaces_fixture_game` turns on two plugins that each declare a `Body`.
- **What a plugin file declares.** The same kinds as a game's file: components, tags, events, actions, machines, resources, structs and enums. An action or a machine of a plugin is a handle that resolves its qualified name when the program starts, so the plugin's header, generated once, works in any game whatever the install order.
- **What a file may name.** A plugin's file may name the namespaces of the plugins in its `PLUGINS`, directly or transitively (`tallies: [counting::Tally; 2]`); the game's file may name those of every plugin the game turns on. CMake passes the closure with `--uses <name>=<dependencies>`. Any other reference is an `oly-schema` error naming the field and the namespace.
- **One definition per C++ type.** The `cpp-plugin` emitter writes the plugin's own header, `oly/<name>/schema.generated.hpp` for an engine plugin, with its types only. The game's header includes each plugin's header in install order.
- A TS client that imports fewer plugins than the module holds still loads, because each declaration has its own stable id; `SchemaMismatchError` names a declaration the module lacks.

## The build

- **Install order is a depth-first walk.** `oly_plugin_order` puts each plugin after its dependencies, once, and keeps the order of the list among independent plugins. A game that lists only `doubling` gets `counting` first. A cycle stops CMake with `plugin cycle: <a> -> <b> -> <a>`, and a name never declared with `unknown plugin <name>`. The walk is deterministic, so the install order, and with it the event dispatch order, is the same on every build.
- **`DIMENSION` is not in the list.** `oly_add_game` maps `2d` to `essentials2d` and `3d` to `essentials3d` with `oly_dimension_plugin` and puts it first. Listing that plugin in `PLUGINS` stops CMake (`<target>: essentials2d comes from DIMENSION; do not list it in PLUGINS`), so a game cannot name its dimension twice.
- **CMake writes `setUpGame`, not `oly-schema`.** `game_setup.generated.cpp` calls `declareSchema`, then `installPluginFrom` for each plugin with an install, in install order, and `configs.checkAllTaken()`. CMake does not compile C++, so it cannot know which plugin has a `Config`: `installPluginFrom` picks `installPlugin<P>(configs.take<P>())` or `installPlugin<P>()` with `if constexpr`, and the generator emits one form for every plugin. Which C++ class a plugin installs is a build fact, not schema data.
- **`game_setup.generated.cpp` is the stamp of the plugin list.** Both schema commands depend on it. Make does not rerun a custom command whose command line changed, so a new `PLUGINS` list would leave the schemas stale; `file(GENERATE)` rewrites the file only when the list changes, so it works as the stamp.
- **One plugin list for both languages.** The game's target writes the C++ schema and, with `TYPESCRIPT`, the TS schema from the same merged schema, because the plugin list lives only in CMake.
- **Engine test games use another function.** `oly_add_engine_test_game` shares the body of `oly_add_game`. It is only for `engine/`, and its games turn on only the plugins of `engine/testing/fixture/plugins/`, because `engine/` never depends on `plugins/`. `DIMENSION` and the essentials belong to `oly_add_game` alone.

## essentials

`plugins/essentials2d/` and `plugins/essentials3d/` give a game, by its `DIMENSION`, `Position`, `Rotation`, `Scale`, `Parent`, `WorldTransform` and the tag `HasChildren`, a parent-child hierarchy with cascade destroy, and the derivation of `WorldTransform`. Why the world transform is derived and what that costs a game: [Transforms](../transforms.md). The 2D plugin has no quaternion code; the 3D one keeps `multiply` and `rotate` in `include/oly/essentials3d/detail/quaternion.hpp`.

`install`, in this order:

1. asserts that the `World` has no `detail::Hierarchy` resource. The resource outlives the `Engine`, so it marks a `World` where the plugin was installed before, by a live `Engine` or a destroyed one: the plugin installs once per `World`, because `imply` refuses a `World` where an archetype holds `Position`, and the old index stopped following the `World` with the old observers;
2. inserts `detail::Hierarchy` (the children index, the slots and the propagation order), which the observers receive as `userData`;
3. registers `imply<Position, WorldTransform>()`, which cannot be undone and so outlives the plugin;
4. registers four observers (`onAdd<Parent>`, `onRemove<Parent>`, `onAdd<WorldTransform>`, `onRemove<HasChildren>`), which its destructor removes;
5. declares `Propagation` and registers `propagateTransforms` in it, and registers `rebuildHierarchy` in `RebuildDerived`.

| Part | What it does |
|---|---|
| children index | `unordered_map` keyed by `(index << 32) \| generation` of the parent, with the list of its children, plus a slot per child so a child leaves in O(1); it changes only in observers and in `rebuildHierarchy` |
| `onAdd<Parent>` | asserts the parent is alive, not the entity and not a descendant; adds the child to the index; adds `HasChildren` to the parent; recomputes the child's `WorldTransform` |
| `onRemove<Parent>` | removes the child from the index through its slot; skips a child the index does not list; removes `HasChildren` from a parent left with no children |
| `onRemove<HasChildren>` | if the index still lists children, the parent is being destroyed: records `destroy` for each, in ascending entity index, so a rebuilt list frees the same slots as one built by adding. When the plugin removes the tag itself, the list is already empty |
| `onAdd<WorldTransform>` | computes the value at once from the locals and the parent's `WorldTransform`, so a child spawned by a command buffer is right in `UpdateAfter` |
| `propagateTransforms` | roots: three passes that carry a change of `Position`, `Rotation` or `Scale` into the change tick of `WorldTransform`, then three passes over the roots whose `WorldTransform` changed (`Position`, then `Rotation`, then `Scale`, each writing its part of `WorldTransform`); children: a cached vector in parent-before-child order, rebuilt by a breadth-first walk of the index when a `Parent` was added or removed, of which only the children whose own components, `Parent` or `WorldTransform` changed, or whose parent's `WorldTransform` changed, are recomputed, with `Lookup` reads of each child's locals and its parent's `WorldTransform` (a child of a parent without `WorldTransform` is recomputed every step) |
| `rebuildHierarchy` | rebuilds the index and the slots from the `Parent` components, the true state, and marks the order dirty; it runs on the first `frame`, for a new game and a restored one, since a restore runs no observer |

A parent without `WorldTransform` counts as the identity: a child's chain stops at it. A child without `Position` has no `WorldTransform`, and propagation skips it.

`checkHierarchy(world)` on the plugin compares the index and the tags with the `Parent` components and returns a `std::expected<void, std::string>` whose error names the first difference and its entity; the tests call it after each operation. A `Parent::entity` written through `get` is not observed, and `checkHierarchy` reports it.

The measured cost of propagation is in [Transforms](../transforms.md#what-it-costs). There is no target. What the perf review found and left as is: each child pays several lookups by entity and, in 2D, a `sincosf` of its parent's angle; any `Parent` change rebuilds the whole child order on the next step.

## physics2d

`plugins/physics2d/` declares the component `physics2d::Body { velocityX, velocityY }` and the `Physics` phase. Its system `physics2d.integrate` adds the `Body` velocity times the fixed step to `essentials2d::Position` for every entity with both. It also declares the component `Collider { layer, mask }`, the tag `Sensor`, the resource `ColliderSettings { cellSize, penetrationSlop }`, the events `ContactBegan` and `ContactEnded` and the `Collision` phase, whose system `physics2d.detectContacts` finds every pair of colliders that touch with a hashed uniform grid and `shapes2d::overlaps`, keeps them in the C++ resource `Contacts` and emits the events when a pair starts or stops touching. The same grid, owned by the C++ resource `ColliderIndex`, answers `raycast`, `overlapping` and `containing` from any system, in parallel. `physics2d.rebuildColliderIndex` fills it once in `RebuildDerived`, before the root machines start, so a query before the first `Collision` finds the colliders that exist then. `Contacts` cannot be rebuilt from the poses, since the response moves the bodies after detection, so `install` gives it to `Engine::saveResource`: its bytes are a `u32` layout version and the pairs in order, each as two entities, and a load refuses another version and pairs out of order. After detection, in the same phase, `physics2d.resolveContacts` separates the solid colliders and removes the velocity between them, and `physics2d.propagateCorrected` recomputes the `WorldTransform` of the corrected bodies with `essentials2d::propagateFrom`. Its `CMakeLists.txt` declares `PLUGINS essentials2d shapes2d`.

## camera2d

`plugins/camera2d/` declares the actions `pan` (2D axis), `zoomIn` and `zoomOut` (buttons), the tag `CameraTarget` and the resources `Camera`, `CameraBounds`, `CameraFollow` and `CameraShake`; it declares `essentials2d`, `math` and `shapes2d`. A game binds the actions, writes its logical size to the `Viewport` and may set `Camera` directly.

The rules are split by the side that applies them. `moveCamera` (`app::Update`) moves and zooms; `Framing`, a fixed-step phase after `UpdateAfter`, follows the `CameraTarget`, limits and decays the trauma of the shake. The late camera repeats `advanceCamera`, the same function `moveCamera` calls, with the rules copied at the extraction, so a pipelined game stays inside the limits with no jump. The shake is an offset of the late camera only, so `Camera`, the hash and a replay do not see it. The settings are split the same way: `SimulationSettings` in the `World`, `FrameSettings` in the frame resources ([camera2d](../../reference/plugins/camera2d.md)).

## inspector

`plugins/inspector/` has no `.oly`, no phase and no system: `install` keeps the `Engine` and registers nothing, so a run with it steps exactly as one without. Its `Plugin` lists the archetypes, entities and `.oly` resources of a `World`, and reads and writes any reflected field by path through `Engine::reflection()` ([inspector](../../reference/plugins/inspector.md)). It is not built under Emscripten, whose libc++ deletes `std::from_chars` for floats (`plugins/CMakeLists.txt`).

## math

`plugins/math/` is types and inline functions, with no system and no `install`, so it is an `INTERFACE` library with no `PLUGINS`: a 2D and a 3D game use it. Its `.oly` declares `Vector2`, `Vector3` and `Random`, so a component or a resource holds them and a save covers them. The functions that must give the same bits on `native` and `web` use only integers, basic operations, `sqrt`, `fmod` and `remainder`. `approach`, `rotate`, `directionOf`, `angleOf`, `springStep` and `advanceSpring` call functions that differ between the two libraries, so they are outside that guarantee ([math](../../reference/plugins/math.md#same-bits-on-native-and-web)).

## crowd2d

`plugins/crowd2d/` is headers only, with no `.oly`, no phase, no system and no `install`, so it is an `INTERFACE` library. `PointGrid<T>` is a counting sort into a table of cells whose sides are powers of two, with about as many cells as points: a cell coordinate is taken modulo the side, so the memory follows the number of points and the world needs no limits. Two far cells may share a place, and the distance filter drops the extra points. The game holds the grid as a resource, fills it in a system of its own and reads it from another ([crowd2d](../../reference/plugins/crowd2d.md)).

## canvas2d

`plugins/canvas2d/` is a CPU writer over the `render2d::TriangleList`: `Canvas` appends vertices, indices and batches and holds no GPU object. It has no `.oly`, no phase, no system and no `install`, so it is built only with `OLY_BUILD_NATIVE_HOST`, as `render2d` is. The drawing and the order by layer are `render2d`'s.

## text2d

`plugins/text2d/` turns a `.ttf` file into two assets: `text2d::Font`, the metrics, and the `render2d::Atlas` it depends on, at `<file>#atlas:<label>`. Both loaders run the same stateless packing over the same bytes, so the rectangles of one match the pixels of the other, at the price of reading the file twice. `Writer` turns text into `Canvas::image` calls. It has no phase, no system and no GPU object. `stb_truetype` is compiled into one source file with its symbols static, so a game with its own copy does not clash.

## sdl_renderer

`plugins/sdl_renderer/` provides the `GpuDevice` role as `"sdl_renderer"`, over an `SDL_Renderer` on the `HostWindow`. It has no `.oly`, no phase and no system: `install` provides a frame service, and its factory returns null with no window. `sdl_renderer::Device::beginFrame` applies the window's logical size and clears; `present` calls `SDL_RenderPresent`. A draw system takes `FrameRes<sdl_renderer::Device>` ([Host devices](host-devices.md)).

## inspector_imgui

`plugins/inspector_imgui/` draws the panel of `inspector` with Dear ImGui over the device of `render2d`, and is built only with `OLY_BUILD_NATIVE_HOST`. With no `native_host::Window` frame resource (a headless run), `install` returns at once, so no phase or system changes the order of a headless run. With one, it declares `Panel` and `Overlay` and registers `inspector_imgui.buildPanel` and `inspector_imgui.drawOverlay`; the first `buildPanel` creates the frontend and its event filter on the `Window`, when the device exists ([The panel](../../reference/plugins/inspector-imgui.md#the-panel)). Dear ImGui is a dependency of this plugin alone: the boundary lint refuses its headers under `engine/` ([Modules and boundaries](modules-and-boundaries.md)).

## recorder

`plugins/recorder/` is the [frame receiver](host-devices.md#the-frame-bracket) of the chosen `GpuDevice`, so it names no renderer and works over each one. It counts the images it receives, and the count is the clock of its outputs, not the time of the game: a slow machine gives the same file as a fast one. It declares no phase: its system `recorder.beginImage` runs in `ExtractBefore`, where no step runs, takes the rows of the `EventLog` and waits for the image that shows them. It has no `.oly` and depends on no plugin, and is built only with `OLY_BUILD_NATIVE_HOST`, because `runOptions` belongs to the native host ([recorder](../../reference/plugins/recorder.md)).

The video is written by another process, `ffmpeg`, so the engine links no codec and ships none. The recorder sets the pipe that SDL opens back to blocking: the slower side then paces the game, with no queue and no thread. Each image is copied once, packed, because the next frame may skip and the image has to be written again.

## Test plugins

Six engine plugins in `engine/testing/fixture/plugins/` prove the mechanism. They are engine plugins, so `engine/` never needs `plugins/`.

| Plugin | `.oly` | Install |
|---|---|---|
| `counting` | `Counter`, event `Counted`, action `poke`, struct `Tally` | `count` in its own `CountingPhase` (fixed step, after `Update`, before `UpdateAfter`), in the set `Counting`, adds 1 to every `Counter`; `counting.extractTotal` in `Extract` sums them into the resource `CounterTotal` |
| `doubling` (`PLUGINS counting`) | `Doubled`, `Ledger { tallies: [counting::Tally; 2] }` | `writeDoubles` in `counting::CountingPhase`, after the set `counting::Counting`, writes `Doubled.value = 2 * Counter.value` |
| `kinematics` | `Body { speed }` | an engine plugin with an install |
| `thruster` | `Body { thrust }` | a public plugin with no `src/`: schema only, no install |
| `lights` | machine `light { off, on }`, action `toggle` | a plugin machine and action |
| `bells` | machine `bell { silent, ringing }`, action `ring` | a second plugin machine and action |

The games that use them, each a doctest suite run by `ctest`:

| Test | Game | Checks |
|---|---|---|
| `fixture.plugins` | `plugin_fixture_game`, `PLUGINS doubling` | the dependency installs first, plugin events are declared before the game's, the dispatch order does not depend on the install order, a plugin component holds a dependency's struct |
| `fixture.namespaces`, `fixture.namespaces.resolution` | `namespaces_fixture_game`, `PLUGINS kinematics thruster` | two `Body` types coexist; `setUpGame` installs the plugin with an install and skips the one without; every schema type resolves before its first use |
| `fixture.order.lights_first`, `fixture.order.bells_first` | `order_<variant>_game`, `PLUGINS lights bells` in both orders | each plugin's action and machine work, a plugin's machine binds under another plugin's state, the install order is the list's |
| `fixture.saves`, `fixture.saves.write`, `fixture.saves.read` | `saves_full_game` and `saves_reader_game` | a save and a restore with plugin types, and a save read by a build with a different schema |
| `ts.testing.wasm` | the web `fixture_game`, `PLUGINS doubling` | a client that imports one namespace loads while the module declares the plugins' namespaces too; the plugins' systems run and their actions bind from TS |

## See also

- [Modules and boundaries](modules-and-boundaries.md#plugin-boundaries): what a plugin may include and link
- [Use a plugin](../../how-to/use-a-plugin.md), [Write a plugin](../../how-to/write-a-plugin.md)
- [Known limitations](../../reference/limits.md): what plugins do not do yet
