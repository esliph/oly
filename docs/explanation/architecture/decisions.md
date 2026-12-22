# Main architectural decisions

[Docs](../../README.md#explanation) · [Oly architecture](README.md)

Each row is a decision in force today: what was chosen, the reason, and the cost the project accepted for it. The specs in `docs/superpowers/specs/` hold the alternatives that were rejected; the module pages of this folder describe how each decision is built.

## ECS

| Decision | Reason | Accepted cost |
|---|---|---|
| Archetype ECS with SoA tables | iteration close to a hand-written SoA | transitions move the entity between tables |
| Memoized `±ComponentId` edges with column mapping | transition with no hash and no allocation | memory per archetype |
| Archetypes removed after K idle collections | bounded archetypes and column memory for games that keep making new combinations | a pass over the idle list per step; query caches and edges updated on removal; an `Archetype*` is stable only until a collection |
| `detail/` + lint instead of pimpl | hot templates inline | boundary enforced by the lint, not by the compiler |
| Separate template API and `ById` API | the hot path pays no indirection | two implementations to maintain |
| `CommandBuffer` with one transition per entity | cheap batched flush | coalescing complexity (covered by fuzz) |
| Observers run under the iteration lock and change structure through a `World`-owned buffer applied before the operation returns | no observer re-enters a transition in progress; the existing asserts catch a direct change at no new cost | a cascade costs one extra flush per round |
| Observer flags cached in edges and archetypes; implied columns stored in edges | with no observer on a transition the cost stays within noise of none (NF-P4); an implication costs no lookup | all flags recomputed when an observer is registered or removed; `Edge` grows by one vector |
| Column of structs, strided view | does not change the `Table` or the query API | strided accessor in TS |
| Internal ids stay dense and per process; external ids are the stable ids | `ComponentId`, `ActionId` and a state index index arrays and masks in the hot path, and only a boundary (save, a client, a plugin binary built apart) names a declaration by stable id | a table from stable id to internal id (`core::IdRegistry`) is built when registration closes |
| Change ticks are 64 bits, one per row and per column, with the column's largest tick beside it | a tick never wraps, so there is no wraparound comparison and no periodic pass that clamps old ticks; a table with no change is skipped without visiting its rows | 8 bytes per row per data component, and a write to the tick beside each mutable access |

## Engine

| Decision | Reason | Accepted cost |
|---|---|---|
| Loop and every engine rule in C++ | a C++-only game does not end up with an incomplete engine | TS needs the callback |
| `Engine` does not own the `World` | the ECS stays below and independent of the engine | two `Engine`s on the same `World` share the scope tag of each machine |
| Declared access and system sets: access comes from the system's signature, conflicts are refused when registration closes, and the order is constraints, then name | the parallel scheduler trusts the declaration in release builds; the order no longer depends on registration or plugin install order | every system declares its parameters, and a plugin that follows the game's systems declares a phase |
| Schedule as a min-heap in `app`, not as entities | tasks do not show up in the game's queries | task scope implemented separately |
| Input in its own module, without a platform interface | edge rules testable without `Engine`; the host only pushes events | — |
| Machines and explicit scope: a game declares machines, a root one starts on the first `frame`, and `scopeTo` ties an entity or a task to a machine; nothing is scoped by default | clean-up by query, the game says what dies with which machine, and a plugin can own a machine | twin archetypes with and without the tag; a game scopes what it wants cleaned up |
| Derived state is built by a `Rebuild` schedule, run once on the first frame before the root machines start | a new game and a restored one build an index or a cache with the same systems, so there is no second path to keep equal | the first frame pays for the rebuild |

## Jobs

| Decision | Reason | Accepted cost |
|---|---|---|
| A pool without work stealing: one atomic counter per parallel query and a ready queue per phase | the measured work is one large uniform loop, which a counter splits with no queue per worker | many small uneven tasks would contend on the counter; revisit when per-job timing shows idle workers behind a contended counter, or when render work brings many small tasks |
| A system that takes `Commands` or `Tasks` runs alone, at its dispatch position | entity ids and task handles are equal on any thread count, with no new constraint for the game | such a system never overlaps another |
| Each system records into its own command buffer and event staging, appended to the phase's in dispatch order before one flush | the flush sees what one thread would have recorded, so no result depends on the thread count | one buffer and one staging per system |
| A parallel query is opt-in per call (`eachParallel`), in blocks of a fixed row count of one table | a system's type does not prove its loop body leaves captured state alone; a constant block size makes the list and order of blocks the same on any thread count | the game keeps the callback's contract by hand; a table smaller than a block is one block |
| The frame schedule runs on the thread that calls `frame` | its systems call SDL, the GPU and Dear ImGui | `Render` work never uses the pool |

## Schema, identity and save

| Decision | Reason | Accepted cost |
|---|---|---|
| `.oly` as the single source + a C++ generator; each client gets generated code | one schema for every environment and language; layout computed once | `./spur ts` builds `oly-schema` first |
| A declaration's stable id is a 64-bit FNV-1a hash of its qualified name | an id is the same in every build, process and environment, so a client built with another set of plugins resolves what it imports by id, and no schema hash is compared | renaming a declaration or moving it to another namespace changes its id; two names with one hash are refused when the schema is merged |
| A plugin `.oly` may declare components, tags, events, actions, machines, structs, enums and resources; action and machine handles resolve their qualified name when the program starts | a plugin's header is generated once, so it does not depend on any game's install order | a handle is resolved at start-up, not a `constexpr` position |
| The TS schema is emitted by the game's CMake target (`TYPESCRIPT`), not by a `./spur ts` loop | the plugin list lives in one place (CMake), so the C++ registry and the TS file always describe the same merged schema | `./spur ts` configures a `wasm-games*` preset before `tsc` |
| The engine's own state (`app::Clock`) is declared in `app.oly`, in the same format as a plugin's | the clock and the pause are saved by the machinery that saves everything else, and every game sees `app` | `app` is a reserved namespace |
| A save is the `World`'s storage as it is, behind `WorldImage`: the allocator, the archetypes in ascending id with their ids and empty marks, and one block per column, copied once per column when every type matches | entity ids, generations, the free list and the row order come back exactly, so a restored run and an uninterrupted one spawn, destroy and iterate the same | what is outside the storage is not saved: an observer and a scheduled task never are, and `save` stops while a task is pending |
| A save holds what the schema describes, and the C++ resources a plugin registers with its own write and read functions (`Engine::saveResource`); any other C++ resource is left out | some state is true state and has no schema form: a list of variable length, such as the pairs that touched in the last step, which the saved components cannot give back because later systems moved the bodies. Left out, a restored game emits other events than the game never saved | those bytes are opaque: no conversion by field, no rewrite of asset handles, no view in the inspector or in TypeScript, and the plugin checks bytes that come from a file |
| A save from another build loads by name, field by field, and returns a `LoadReport`; what it cannot read is refused before the first write | a game keeps its players' saves across a plugin added or removed, and a refusal leaves the `World` as it was | the report is the only trace of a dropped type or a zeroed field, and a type whose field changed its type is refused, not converted |

## Plugins

| Decision | Reason | Accepted cost |
|---|---|---|
| The `Engine` owns the plugin instances and destroys them in reverse install order | a plugin's state is a resource in the `World` that its systems declare as `Res<T>`; a game reaches the instance with `plugin<P>()` | observers belong to the `World`, which outlives the `Engine`, so a plugin's destructor must remove the observers it registered |
| `setUpGame`, generated by CMake, is the game's entry point | one call declares the schema and installs the plugins in dependency order, so no plugin needs a line of game code | `declareSchema` stays, called only by `setUpGame`; a test executable that is not a game defines `setUpGame` by hand |
| `DIMENSION` turns `essentials2d` or `essentials3d` on, and the games do not declare `Position` | one plugin per dimension, so a 2D game pays nothing for quaternions and the components have one definition | a game cannot opt out of `essentials`; parents and non-parents live in different archetypes (the `HasChildren` tag) |
| Two plugin functions: `oly_add_engine_plugin` for the engine's (`oly::<name>`), `oly_add_plugin` for a game's and a third party's (`<name>`) | the engine's plugins keep their `oly::` names and a game's plugin needs no path in the repository root or `src/`; one CMake rule each | two conventions to document; a name that is `game`, `app` or `oly` is refused |

| A game draws by components; `render2d` owns extraction and draw | a game says what is drawn with `Sprite` and `TileChunk`, so the snapshot layout, the batching and the chunk uploads change without touching a game | what the two components cannot say is drawn by the game's own system on the device, ordered against `render2d.drawFrame` |
| Sprites of a layer are ordered by `depth`, atlas and entity, never by row | removing a row moves the last one into its place, so an order by rows swaps two overlapping sprites when an unrelated entity dies | 24 bytes of sort key for each extracted sprite; a sort in each frame whose order changed, about 0.4 ms for 100 000 sprites of which 100 die in the frame and 5 ms when every depth moves (2026-12-22); atlases that alternate in depth split the draw calls |

## Environments and clients

| Decision | Reason | Accepted cost |
|---|---|---|
| C++ first, clients grouped by environment, C++ not a client | the engine is complete in C++; a client only adds language conveniences and each environment has one host | a game in another language depends on the C API |
| A per-engine script invoker set through the C API; the web host installs the JS one | the core knows no environment; a managed client passes its own handle in `userData` | one function pointer and one `userData` per engine; dispatch by `kind` in each client |
| C API headers as valid C (`.h`) | a C, C#, Rust or Lua client consumes the real ABI | handles need `typedef`s and `struct` tags |
| `@oly/core` without DOM, `@oly/web-host` with DOM | the TS core runs in node, browser and worker | two packages |
| The host is a library the game calls: a game derives `Game` and starts with `runGame` (`oly::native_host::runGame<G>` on native, `runGame(new G())` on the web); `run` and the web loop stay for a game that drives the loop itself | `main` drops to one line and stays the game's; the class gives configuration and state a home, and the game's state reaches systems as resources, which `onStart` inserts; the pieces stay usable, so a headless test needs no second entry point | `runGame` hides the order of the steps; a game that wants another order uses the pieces |
| The host hands a front end the SDL events through the event filters of `native_host::Window`; `run` offers each event to every filter before the action map | a filter decides before the action map sees the click, with no delay for any game; consumption is an OR, so registration order does not matter; only a press and a motion can be withheld, so a release is never lost | the plugin depends on `native_host` and builds only with the native host; a second consumer with other semantics turns the hook into an input layer. Rejected: pushing events into a resource (the action map has already received the click), and Dear ImGui inside `native_host` (every native game would link a UI library) |
| The native front end of the inspector is Dear ImGui over `SDL_Renderer`, in the plugin `inspector_imgui`, which draws in a frame phase after `Render` | the panel takes no engine code and no per-component code; a headless run registers nothing; the library is fetched only with the native host | the panel is a second consumer of the SDL events, and a person cannot use it with the keyboard alone. Rejected: a panel drawn with the game's own sprites (it would grow into a UI toolkit), and a second window (it needs a second renderer and event loop) |

## Publishing and toolchain

| Decision | Reason | Accepted cost |
|---|---|---|
| One version for the tag, the `oly-tools` archives, the npm tarballs and the images; `0.x` minors may break | a game pins one number and gets a tested set | no partial release; a breaking change in `0.x` is not signalled by the number |
| The tag is the C++ source and is created last, on the tested commit | a tag pushed before the checks would be a published version that did not pass them; no separate source asset | `FetchContent` at a real tag is first exercised by games, after publishing |
| Releases are cut by hand (`workflow_dispatch`) from `master`, with `dry_run` on by default | the author decides when; a rehearsal costs one click | no release on every push |
| `oly` is a POSIX sh launcher that fetches the tools of the version a game pins; the version's `Spurfile` holds the tasks | no copy of the tasks in a game, so they never drift; the launcher rarely changes | four commands (`new`, `upgrade`, `self-update`, `--version`) live in the launcher and cannot change per version |
| A desktop game gets the engine compiled, as a public CMake package beside the source | a game does not compile the engine again, and `find_package` is what C++ developers know. Rejected: a private repository with binaries only, which reopens the license and where releases live | three more archives to build and test per release, 100 MB each |
| The package has Debug and Release, for Linux and Windows; the web compiles from source | the everyday build is Debug, and its contracts are inside compiled functions. Rejected: Release only, which leaves the everyday build slow; the web too, which doubles the release's work | a web game compiles the engine once per build folder |
| `FetchContent_Declare` with `FIND_PACKAGE_ARGS` chooses between package and source | one declaration for both, and a package that does not fit falls back by itself. Rejected: a branch in every game's CMake; `find_package` only, which leaves local mode and the web without a way | an existing game adds one line to use the package |
| SDL3 is inside the package; `OLY_USE_SYSTEM_SDL3` links another one, from source | one download, with the version the tests use. Rejected: an SDL3 from the system, which is hard to install for MinGW and is not the tested one | a game with its own SDL3 compiles the engine |
| The package keeps the target names `oly::<module>` | a game's `target_link_libraries` is the same with both. Rejected: `Oly::Oly`, a second name for the same thing | the names do not follow the usual `Package::target` capital |
| `oly-schema` ships prebuilt in `oly-tools`, linux-x64 static and windows-x64 MinGW static | a host tool with no ABI link to the game; a web game on Windows needs no native compiler to generate the schema | two more binaries to build and test per release |
| `OLY_RELEASE_URL` is the base of every download, with GitHub's layout (`download/v<V>/`, `latest/download/`) | the staged tests and a mirror use the same code path as GitHub, with no test-only branch | a mirror must copy the layout |
| `VERSION` and `oly` are release assets | "the latest version" is one small file `curl` reads, and the pipe that creates a game and `latest_version` need no API call or token | two more files in every release |
| The launcher is committed in each game as `./oly`; a copy installed on the `PATH` hands over to it | a clone works with no step before it, and no command touches the `PATH` or a shell profile | the file is copied into each game and changes only with `oly upgrade` |
| `cmake/mingw-w64.cmake` is in `oly-tools` | a Linux game that builds the `.exe` has no engine checkout to take the toolchain file from | the file is copied from `cmake/toolchains/` at packaging |
| Local mode (`OLY_ENGINE_DIR`) replaces tools, source, `oly-schema` and npm packages and edits no file of the game | an engine change shows in a game without a release and without a dirty `package.json` | the npm packages are compiled over the installed tarballs, and `node_modules/.oly-install` marks the platform and mode so that a change reinstalls |
| `OLY_WERROR` is on only when the engine is the top-level project | a game's warnings are the game's own; the engine's `-Werror` must not break a game on a newer compiler | a game gets `-Wall -Wextra -Wpedantic` but not `-Werror` unless it asks |
| `OLY_SCHEMA_TOOL` is an input, and `CMakePresets.json` stays container-only | the game tasks pass the configure options directly, so no preset file is copied into each game | the game `Spurfile` builds the CMake command line |
| `toolchain.env` is the one place for toolchain versions; the Emscripten version must be equal, the others are minimums | the engine is tested with one emsdk, and the image tests set the minimums | the minimums are not bisected, so an older toolchain is untested rather than known to fail |
| The `windows` image takes MinGW from Debian and fails its build below `MINGW_GCC_MINIMUM` | no MinGW pinned from elsewhere | the version follows Debian `trixie` |
| The `wasm` image builds `oly-schema` with emsdk's Clang (`CC=clang`) | Ubuntu's default GCC there is below `GCC_MINIMUM` | the schema tool is built by a different compiler in that image |
| Windows hosts: MSYS2 UCRT64 and Ninja, from Git Bash; no MSVC, no macOS, no PowerShell or `cmd` | one host toolchain to test; CMake's default generator on Windows (Visual Studio) drives neither MinGW nor Emscripten | the guide names the packages, and a reader on another shell is told to use Git Bash |
| Game builds are `Debug`; shipping has its own build, `oly package` | `OLY_ASSERT` stops a contract violation in a game, as in the engine's debug presets; a package is a `Release` with its own directory, symbols and host behavior | Debug stays the default; `--release` is for measuring, and a player's build is made by a different command |
| CMake describes what goes into a package, and `oly package` configures, builds, installs and zips | a game that generates its assets declares them in its own CMake, and the rules are reused by the prebuilt engine and by MSVC | the logic is in two places: the CMake rules and the task that runs them |
| The game marks its development plugins (`DEV_PLUGINS`), and a package never has them | a player cannot edit the world or pay for the timing, and a plugin in `PLUGINS` that needs one stops the configure | the game wraps code that uses one in `#if OLY_DEV_PLUGINS`, and a tester's build with the panel is the debug build |
| A distribution is data in a generated source of the game (`buildInfo()`), not a definition on the engine's targets | the engine's libraries are the same in every `Release` build, which a prebuilt engine needs | the host reads it at run time: one branch at start |
| The template and the game tasks live in the engine (`templates/game/`, `tools/oly/`), and the template game is minimal | the template is tested by the consumer test at every release and cannot drift from the engine | the engine's test games check the engine at `HEAD`, and only the consumer test, at release, builds a whole game from the template |
| Floating-point contraction is off on every target | the same input gives the same bits on GCC, Clang and Emscripten, and on a preset with `-mfma` | a game built with `-mfma` loses the fused multiply-adds it did not write |
| Change ticks are 64 bits | no wraparound code and no clamp pass that would make a step spike | 8 bytes per row per column |
