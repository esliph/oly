# Repository map

[Reference](../../README.md#reference) · Why: [Modules and boundaries](../../explanation/architecture/modules-and-boundaries.md)

Where each part of the engine lives, the name of each build target, and the shape of a module and of a plugin.

## Folders

```
CMakeLists.txt  CMakePresets.json  Spurfile  spur      the C++ build and the task runner
Dockerfile  Dockerfile.wasm  Dockerfile.windows       the images of the dev, wasm and windows services
docker-compose.yaml  docker-compose.tsan.yaml         the services; the TSan override of ./spur tsan-test
toolchain.env                                         the toolchain versions
package.json  tsconfig.base.json  tsconfig.json       npm workspaces and TypeScript project references
cmake/            the build functions (Oly*.cmake, Dependencies.cmake), the engine package (OlyInstall.cmake, OlyConfig.cmake.in), toolchains/mingw-w64.cmake, tests/
engine/
  runtime/        the C++ core, one module per folder
    core/         utilities with no dependency: assert, stable ids, reflection descriptors, the job pool
    ecs/          the archetype ECS
    input/        input actions (ActionMap)
    assets/       asset handles and the sources that give them bytes
    app/          the Engine: loop, phases, systems, events, schedule, states, save and restore
    capi/         the C API oly*, OlyWorld, OlyEngine, the schema registry
  environments/   one folder per environment
    native/host/                     native_host: the SDL3 window, input translation and the loop of a desktop game
    web/host/native/                 web_host: the C++ linked into every web game's WASM (the script invoker)
    web/host/js/                     @oly/web-host: the browser layer
    web/clients/typescript/core/     @oly/core: the engine on the TypeScript side, with no DOM
    web/clients/typescript/codegen/  the TypeScript emitter of oly-schema
  schema/
    format/       the .oly language and its test corpus
    codegen/      oly-schema: parser, validation, layout, stable ids, the C++ emitter
  testing/        @oly/testing (private): the fixture game, the WASM tests, the boundary benchmarks
    fixture/plugins/  the engine's test plugins
plugins/          one folder per plugin: essentials2d, essentials3d, physics2d, math, crowd2d, camera2d, canvas2d, text2d, inspector, inspector_imgui, recorder
games/            the validation game, built with oly in local mode; the engine does not depend on it
tools/
  oly/            the launcher, the game Spurfile, docker-compose.yaml of --docker, and their shell tests
  release/        the release scripts: version check and set, images, oly-tools archive, engine package, stage, staged consumer test
  *.py, *.sh      measurement and lint scripts
templates/
  game/           what oly new copies: common/, web/ and native/
docs/             the documentation; superpowers/ holds the specs and plans per phase
.github/workflows/  ci.yml (every push and pull request) and release.yml (the release pipeline)
.claude/          Claude Code skills, agents and settings
```

## Targets

| Target | Folder |
|---|---|
| `oly::core` | `engine/runtime/core` |
| `oly::ecs` | `engine/runtime/ecs` |
| `oly::input` | `engine/runtime/input` |
| `oly::assets` | `engine/runtime/assets` |
| `oly::app` | `engine/runtime/app` |
| `oly::capi` | `engine/runtime/capi` |
| `oly::native_host` | `engine/environments/native/host` |
| `oly::web_host` | `engine/environments/web/host/native` |
| `oly::<plugin>` | `plugins/<plugin>/native` |
| `oly-schema` | `engine/schema/codegen` |
| `@oly/core` | `engine/environments/web/clients/typescript/core` |
| `@oly/web-host` | `engine/environments/web/host/js` |

## Shape of a C++ module

```
engine/runtime/<m>/
  CMakeLists.txt            oly_add_module(NAME <m> DEPENDS ...)
  include/oly/<m>/          public headers
  include/oly/<m>/detail/   internal headers (namespace oly::<m>::detail)
  src/                      implementation, taken by glob
  tests/                    doctest suites and death cases
  bench/                    benchmarks (ecs only)
```

The include path repeats the module name: `#include "oly/ecs/world.hpp"`.

## Shape of a plugin

```
plugins/<p>/
  <p>.oly                   the plugin's schema (optional)
  native/
    CMakeLists.txt          oly_add_engine_plugin(NAME <p> [SCHEMA ../<p>.oly] DEPENDS ... [PLUGINS ...])
    include/oly/<p>/        public headers; plugin.hpp declares oly::<p>::Plugin
    src/                    implementation, taken by glob, at least one file
    tests/                  doctest suites
    bench/                  benchmarks (optional)
```

`plugins/CMakeLists.txt` adds each plugin's `native/` folder. `inspector` is not built under Emscripten, and `inspector_imgui` only with `OLY_BUILD_NATIVE_HOST`.

## Build functions

The functions in `cmake/`. A game calls `oly_add_game` and a plugin `oly_add_plugin`: [CMake](../cmake.md).

| Function | File | What it does |
|---|---|---|
| `oly_add_module(NAME <m> [DEPENDS ...] [OBJECT \| HEADER_ONLY])` | `OlyModule.cmake` | creates `oly_<m>` (alias `oly::<m>`) from `src/*.cpp` and links only the `DEPENDS` |
| `oly_add_test(MODULE <m> NAME <suite> SOURCES ... [SUPPORT ...])` | `OlyModule.cmake` | registers a doctest suite as the executable `<m>_<suite>` and the test `<m>.<suite>` |
| `oly_add_contract_death(MODULE <m> SOURCE <file> CASES ...)` | `OlyModule.cmake` | registers a module's death cases as `<m>.contract_death.<case>`, only with asserts on |
| `oly_add_to_module_tests(<m> <target>)` | `OlyModule.cmake` | makes the target `oly_tests_<m>`, on first use, depend on a test executable; `oly_add_test` and `oly_add_contract_death` call it, and a test built with `add_executable` calls it itself. `./spur check <m>` builds that target |
| `oly_add_bench(MODULE <m> NAME <n> SOURCES ...)` | `OlyModule.cmake` | registers the benchmark executable `<m>_bench_<n>` |
| `oly_add_engine_plugin`, `oly_add_plugin` | `OlyPlugin.cmake` | a plugin of the engine, or of a game or third party ([CMake](../cmake.md#oly_add_plugin-and-oly_add_engine_plugin)) |
| `oly_plugin_order` | `OlyPlugin.cmake` | the install order of a plugin list: dependencies first, each plugin once, list order among independent ones |
| `oly_schema_tool` | `OlyPlugin.cmake` | the `oly-schema` a custom command runs: the `oly-schema` target, or `OLY_SCHEMA_TOOL` |
| `oly_add_game` | `OlyGame.cmake` | a game ([CMake](../cmake.md#oly_add_game)) |
| `oly_add_engine_test_game` | `OlyGame.cmake` | `oly_add_game` with no `DIMENSION` and no plugin turned on by it, for the engine's test games; the lint rejects it outside `engine/` |
| `oly_warnings`, `oly_wasm_exceptions`, `oly_wasm_node_env` | `OlyWarnings.cmake`, `OlyWasm.cmake` | warnings, no floating-point contraction, and the Emscripten settings of the tests |
| `oly_check_build_toolchain` | `OlyToolchain.cmake` | the check of the toolchain against `toolchain.env` |

## See also

- [Boundary rules](boundary-rules.md)
- [Commands](commands.md)
