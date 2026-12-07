# Boundary rules

[Reference](../../README.md#reference) · Why: [Modules and boundaries](../../explanation/architecture/modules-and-boundaries.md)

The `oly.lint.boundaries` test runs `tools/check_boundaries.py` over the repository; `oly.lint.boundaries_selftest` tests the script. CMake registers both only when the engine is the top-level project, Python 3 is found, and the build is not Emscripten or has `OLY_BUILD_GAMES`.

The lint reads the manifest that CMake writes to `<build folder>/oly_boundaries.json`: the modules, plugins and games, with their folders and dependencies. It reads `.hpp`, `.cpp`, `.h`, `.c` and `.inl` files as C++, `.ts` files as TypeScript, and `CMakeLists.txt` and `.cmake` files for the CMake rules. It skips the folders `build`, `node_modules`, `.git`, `.superpowers`, `dist`, `dist-tests` and `.claude`. It prints one line per violation, `<file>:<line>: <reason>`, and exits with 1; with no violation it prints nothing and exits with 0.

A file belongs to the module, plugin or game with the longest folder that contains it. In an include `oly/<x>/...`, `<x>` matches `[a-z0-9_]+`.

## C++ rules

| Rule | Reason printed |
|---|---|
| A module, plugin or game includes `oly/<x>/...` without `<x>` in its `DEPENDS` or `PLUGINS`. | `<owner> includes oly/<x> without declaring <x> in DEPENDS` |
| `oly/<x>/detail/` is included outside the folder of module or plugin `<x>`. Files under `engine/testing/fixture/` may include it. | `oly/<x>/detail is internal to module <x>` |
| A file in `engine/` includes a plugin whose folder is under `plugins/`. | `engine cannot depend on plugin <x>` |
| A file in `engine/runtime/` or `engine/schema/` includes a module of `engine/environments/`. | `engine/runtime cannot depend on environment <e> (oly/<x>)`, `engine/schema cannot depend on environment <e> (oly/<x>)` |
| A file of one environment includes a module of another. | `environment <a> cannot depend on environment <b> (oly/<x>)` |
| `__EMSCRIPTEN__`, `__EMSCRIPTEN_<x>__`, `EM_*`, `EMSCRIPTEN_*` or `<emscripten...>` outside `engine/environments/web/` and `c_api.h`. A file under a `tests/` or `bench/` folder may use `__EMSCRIPTEN__` alone. | `Emscripten (<match>) is allowed only in engine/environments/web/ and OLY_API` |
| A file in `engine/` includes a Dear ImGui header (`imgui*`, `imconfig.h`, from any folder; never an `oly/` header). | `Dear ImGui is allowed only in plugins` |

## CMake rules

| Rule | Reason printed |
|---|---|
| `oly_add_engine_test_game` in a `CMakeLists.txt` outside `engine/`. | `oly_add_engine_test_game is only for engine/` |
| `oly_add_engine_plugin` in a `CMakeLists.txt` outside `engine/` and `plugins/`. | `oly_add_engine_plugin is only for plugins/ and engine/` |
| A `target_link_libraries` in a `CMakeLists.txt` or `.cmake` file of `engine/` that names `imgui` or `oly_imgui`. | `Dear ImGui is allowed only in plugins` |

## TypeScript rules

| Rule | Reason printed |
|---|---|
| `@oly/core/internal` imported outside `engine/`. | `@oly/core/internal can only be used inside engine/` |
| `@oly/core/generated` imported outside `*.generated.ts` files and `@oly/core`. | `@oly/core/generated can only be imported by generated code (*.generated.ts)` |
| `@oly/web-host` imported in `@oly/core`. | `@oly/core cannot depend on @oly/web-host` |
| A relative import that leaves its package (the nearest folder with a `package.json`). | `relative import crosses packages; use the package name` |
| A package of an environment imported from `engine/runtime/`, `engine/schema/` or another environment. | the environment reasons of the C++ rules, with `@oly/<name>` in place of `oly/<x>` |

## Game names in plugins

The lint takes the folder names under `games/` as game names. It rejects a game name, as a whole word in any identifier style, in the path or in a line of any file under `plugins/`. The reason is `game name <name> in plugins/`; a name in the path is reported as `<file>: game name <name> in plugins/`, with no line.

## See also

- [Repository map](repository.md): the folders the rules name.
- [Code style](code-style.md).
