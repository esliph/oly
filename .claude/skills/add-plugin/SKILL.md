---
name: add-plugin
description: Adds an engine plugin to this repository (a new folder in plugins/) with everything it needs to be built, tested and documented - the CMake target and its registration, the .oly schema, the Plugin class and its phase, the tests, the reference page, the rows of the index and architecture tables, and the CHANGELOG entry. Use whenever you create, scaffold, plan or finish a plugin of the engine, move engine or game code into a new plugin under plugins/, or check that an existing plugin is fully wired, even if the user only says "let's add audio2d" or "make this reusable by every 2D game". Not for a plugin that lives in a game's own repository, nor for changing the behaviour of a plugin that is already wired.
argument-hint: "<plugin name> [what it adds]"
---

# add-plugin

Most of what a plugin needs fails loudly: a wrong `DEPENDS` does not link, a bad name stops the configure. This skill is about the rest. A folder missing from `plugins/CMakeLists.txt` is never built. A phase with no order against another plugin's passes its own tests and stops the first frame of a real game. A plugin missing from a docs table is invisible to its reader. No build or test reports these, and plugins already in the tree have missed some of them.

## Boundary

**Territory**: chooses the kind of plugin and the shape of its folder, defines every place a new engine plugin must be registered, and decides when it counts as fully wired.

**Outside the boundary**: whether the engine should have the plugin and what its public surface is (the approved design decides); how a test is written and registered; the wording and format of docs pages and of the changelog; how commands run; creating the commit, which is the user's act.

**What I don't need to know**: the internals of the ECS or of the `Engine`. A plugin uses only public headers. If it cannot be written that way, the engine needs a change first: say so and stop.

**Edge contract**: I receive a name and an approved idea of what the plugin adds. I deliver the plugin built, tested, documented and reported as wired by the script of step 6.

## 1. Settle what is being added

| The plugin | Goes in | Follow |
|---|---|---|
| serves any game and ships with the engine | `plugins/<name>/`, `oly_add_engine_plugin` | this skill |
| belongs to one game or to a third party | that game's repository, `oly_add_plugin` | `docs/how-to/write-a-plugin.md`, and stop here |
| exists only to test the plugin mechanism | `engine/testing/fixture/plugins/` | the plugins beside it, and stop here |

A new plugin is new public API, so `docs/how-to/contributor/make-a-change.md` asks for an agreed design first. With no spec, plan or clear description from the user, propose these six answers in a few lines and wait for a yes. They are expensive to change once games use them:

1. the name, `[a-z][a-z0-9_]*`, with the suffix `2d` or `3d` when it works in one dimension only;
2. what the `.oly` declares, if anything;
3. the phase its systems run in (step 4);
4. the modules (`DEPENDS`) and plugins (`PLUGINS`) it uses;
5. where it builds: everywhere, native only, or only with the native host.
6. its options, if any: a `Config` read once at install and a `Settings` applied while the game runs, and the side of the frame where it applies the `Settings` (`docs/reference/cpp/plugins.md#config-and-settings`). Options never go in the `.oly`.

## 2. Copy the shape of the closest plugin

Read one existing plugin whole before writing. It shows the current conventions better than a template here could, because it compiles.

| The new plugin has | Closest model |
|---|---|
| a schema, systems and resources | `plugins/camera2d/` |
| calls for tools, with no schema and no system | `plugins/inspector/` |
| types and functions only, nothing to install | `plugins/shapes2d/` |
| a dependency on other plugins, and benchmarks | `plugins/physics2d/` |
| a window or a GPU device | `plugins/sdl_renderer/`, `plugins/render2d/` |
| a `Config` or a `Settings` | `plugins/profiler/` (a `Config`), `engine/testing/fixture/plugins/tuning/` (both, one on each side) |

```
plugins/<name>/
  <name>.oly                                 only when it declares types
  native/
    CMakeLists.txt
    include/oly/<name>/plugin.hpp            absent in a types-only plugin
    src/plugin.cpp                           required when plugin.hpp exists
    tests/CMakeLists.txt
    tests/<suite>.cpp
```

`docs/how-to/write-a-plugin.md` explains the class and `install`, but for a game's plugin. An engine plugin differs in this:

| | Game's plugin | Engine plugin |
|---|---|---|
| function | `oly_add_plugin` | `oly_add_engine_plugin` |
| namespace, headers | `<name>::`, `include/<name>/` | `oly::<name>::`, `include/oly/<name>/` |
| target | `<name>` | `oly_<name>`, alias `oly::<name>` |
| sources | the plugin's folder | its `native/` folder, with the `.oly` one level above |

## 3. Register it in the build

`plugins/<name>/native/CMakeLists.txt`:

```cmake
oly_add_engine_plugin(NAME <name> SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/../<name>.oly DEPENDS core ecs app PLUGINS <plugins>)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
```

- Leave out `SCHEMA` or `PLUGINS` when there is none.
- List every module and plugin whose header the code includes, tests too. Dependencies are transitive, so an undeclared one compiles; only the boundary lint rejects it.
- Link a third-party library with `target_link_libraries(oly_<name> PRIVATE ...)`. Use `PUBLIC` only when the game must call that library too.

Then add `add_subdirectory(<name>/native)` to `plugins/CMakeLists.txt`. The position matters twice:

- **After the plugins it lists in `PLUGINS`.** The lookup happens at configure time: an earlier line stops with `unknown plugin`.
- **In the block of where it builds**: unconditional, `if(NOT EMSCRIPTEN)`, or `if(OLY_BUILD_NATIVE_HOST)`.

## 4. Give its systems a place in the loop

Two phases of one schedule with no path of constraints between them stop the first frame (`docs/reference/contract/loop.md`). The plugin's own tests install only the plugin and what it depends on, so they cannot show this. A game always has the essentials plugin of its `DIMENSION`, and may have all the others.

So list the phases that exist before choosing one:

```sh
git grep -n "addPhase<" -- plugins
```

For each phase in the same schedule, there must be an order against yours. In particular, `.after<Update>().before<UpdateAfter>()` alone is not enough in the fixed step: the `Propagation` phase of the essentials sits in the same gap. The choices, simplest first:

- **No phase of its own.** Register the system in `Update` or another phase of the engine. It is fine when a TypeScript system will not need an order against it.
- **After `UpdateAfter`.** This is ordered against every phase that ends before it. Check that no other plugin sits there too.
- **Between two phases of another plugin**, which then goes in `PLUGINS`, because ordering against a phase means naming its type.

If yours has no order against the phase of a plugin it should not depend on, that is a design question: show it to the user instead of adding the dependency to silence the error.

In `install`, also:

- Prefix the system names with the plugin's name (`<name>.<system>`): names are unique in the `Engine`, so a short one can collide with a game's.
- Insert a resource only when the `World` has none, so the value a game set first stays.
- Remove in the destructor the observers `install` registered, because the `World` outlives the plugin.
- With no window or device, return without registering anything, so a headless run stays the same.

No file under `plugins/` may contain the name of a folder of `games/`, not even in a comment: the lint rejects it.

## 5. Test it

Write the tests first. Register each suite, and each case of a contract violation, in `tests/CMakeLists.txt`: a test file that is not listed there is never compiled, and nothing warns. At least cover:

- what the systems do to the components and resources;
- `install` on a `World` that already holds the plugin's resource;
- one death case for each `OLY_ASSERT` the plugin adds;
- for a plugin with a phase: the order of the phases, read from the flush timings as `plugins/physics2d/native/tests/phases.cpp` does.

That last test sees only the plugins yours declares. To catch the conflict of step 4, add a temporary suite that installs yours with every other plugin that has a phase in the same schedule (one essentials at a time) and calls `engine.frame(0.0)`. Link them to that suite only, with `target_link_libraries(<name>_<suite> PRIVATE oly::<other>)`, then delete the suite: the boundary lint rejects an include of a plugin yours does not declare, so it cannot stay.

Run only this plugin's tests while you work:

```sh
./spur check <name>
PRESET=native-games ./spur check <name>   # a plugin in the OLY_BUILD_NATIVE_HOST block
```

The `dev` preset does not build the native host, so there the first form does not find a plugin of that block. Tests that need a GPU also stay out of the Windows cross-build; `plugins/render2d/native/tests/CMakeLists.txt` shows how.

## 6. Document it and prove the wiring

`docs/reference/contributor/docs-style.md` holds the format of each page and of the changelog. The places for a new plugin are:

| File | What goes in |
|---|---|
| `docs/reference/plugins/<name>.md` | the reference page, with its `Config` and `Settings`, the side of the `Settings` and when a change applies; the file name uses `-` where the plugin name has `_` |
| `docs/reference/plugins/README.md` | a row: what it adds, how to turn it on, environments |
| `docs/README.md` | a row in the Plugins table |
| `docs/explanation/architecture/plugins.md` | a `## <name>` section on how it works inside, and a row in the phase table for each phase it adds |
| `docs/explanation/architecture/modules-and-boundaries.md` | a row with the same `DEPENDS` and `PLUGINS` as the CMake |
| `docs/explanation/architecture/README.md` | its name in the diagram |
| `docs/reference/contributor/repository.md` | its name in the `plugins/` line |
| `CHANGELOG.md` | an entry in `## Unreleased`, under `### Migration`: a game keeps working without it |
| `docs/reference/glossary.md`, `errors.md`, `limits.md` | a new term, a new error message, a known limit, when there is one |

Then run the checker from the repository root. It reads files only and needs no build:

```sh
./spur dev python3 -I .claude/skills/add-plugin/scripts/check_wiring.py <name>
```

It prints one line per missing place and exits with 1 if there is any. It sees that a row exists, not that the row is right, so read what you wrote. With no name it checks every plugin. Problems of other plugins are not part of this task: report them, do not fix them.

Finish with the boundary lint (on the tree that `check` configured), the format, and the links, after `git add -N` on the new pages:

```sh
./spur dev python3 -I tools/check_boundaries.py --root . --manifest build/dev/oly_boundaries.json
./spur format-check <the new .cpp and .hpp files>
./spur dev python3 -I tools/check_links.py --root .
```

For a plugin in the native host block, give the lint the manifest of `build/native-games/`: the one of `dev` does not list the plugin, so the lint would skip its includes and pass.

## Final report

State what the plugin adds, where it builds and which phase it uses. List the files created and changed, then the evidence: the test count, the output of the checker and of the lint. Say what did not run, such as the WASM or Windows builds. Propose the commit message (`feat(<name>): ...`, in English) without committing.
