# Phase 7c: the engine as a prebuilt CMake package — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** a native game gets the engine compiled, in Debug and Release, through `find_package`, and `oly` downloads that package by itself.

**Architecture:** the engine's CMake gains install rules behind `OLY_INSTALL`, and an `OlyConfig.cmake` that fills the same global properties a source configure fills, so `oly_add_game` does not know which mode it runs in. The template declares the engine once, with `FIND_PACKAGE_ARGS`; `oly` picks the mode with `oly_DIR`. A package that does not fit the consumer refuses itself, says why, and the game builds from source.

**Tech Stack:** CMake 3.25+, POSIX sh, GCC 14, MinGW (Debian MSVCRT, MSYS2 UCRT64), SDL3 3.2.30, Wine, GitHub Actions.

**Spec:** `docs/superpowers/specs/2026-12-21-phase7c-engine-package-design.md`. Read its **Revision of 2026-12-22** first: it wins over the sections below it.

## What the trial proved, and what it decides

- `install(EXPORT)` works with the engine as it is: SDL3's own export set supplies `SDL3::`, and the `OBJECT` library `capi` installs its objects under `lib/objects/`.
- **D1.** With a toolchain file whose `CMAKE_FIND_ROOT_PATH_MODE_PACKAGE` is `ONLY`, `CMAKE_PREFIX_PATH` does not find the package, and the `find_dependency(SDL3 ...)` inside it needs `NO_CMAKE_FIND_ROOT_PATH`.
- **D2.** CMake does not apply the cross-compiling emulator to an imported executable. The schema command must be the list `<emulator>;<path>`; the dependency stays the plain path.
- **D3.** The engine does not compile with `-Werror` at `-O3 -DNDEBUG -g`: `crash_handler_linux.cpp:75` gives `-Wstringop-truncation`. The package build passes `OLY_WERROR=OFF`, as the `schema-tool` presets do.
- **D4.** With `-ffile-prefix-map`, the only installed file that names the build folder is `lib/pkgconfig/sdl3.pc`. The package leaves `lib/pkgconfig` out.
- **D5.** `oly_add_game` with `OLY_DISTRIBUTION=ON` fails in package mode today: `OlyPackage.cmake` looks for the engine's `LICENSE` beside `cmake/`.

## Global Constraints

- Toolchain only through `./spur`. There is no C++ compiler on the host.
- `<platform>` of an engine package is `linux-x64`, `windows-x64-msvcrt` or `windows-x64-ucrt`. The archive is `oly-<version>-<platform>.tar.gz`, with one root folder of the same name, on every platform.
- Exported names are today's: `oly::<module>`, `oly::<plugin>`. The Debug libraries have the suffix `d`.
- The package's libraries get no definition a source build of the same configuration does not have.
- A `CMakeLists.txt` with no `FIND_PACKAGE_ARGS` keeps building from source.
- Local mode always builds the checkout. A web game always builds from source.
- `engine/` never names a game and never depends on `plugins/`.
- Usage errors exit with 64, failures with 1.
- A public change updates `docs/` and `CHANGELOG.md` `## Unreleased` in its own task (`docs/reference/contributor/docs-style.md`).
- Style for every implementer: no comment by default, only a reason, a measurement or a silent trap. Blank lines separate steps, never after an opening or before a closing. Full names.
- Commits end with `Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>`.

## Review Focus

1. **The user's home has a space or an accent** (`/home/joão silva/.oly`): the download, the configure and the build work. Task 7.
2. **A download is cut or corrupt:** the task stops with the URL, and the next run downloads again instead of trusting half a folder. Task 7.
3. **A game built from source by an older `oly` is upgraded, in the same `build/cmake`:** the next build uses the package, with no `oly clean`. Task 7.
4. **The package refuses the machine** (old glibc, another runtime, asserts on in Release): the user reads the reason and the game still builds. Tasks 4 and 5.
5. **The game brings its own SDL3:** the configure stops and names the way out, instead of linking two copies. Task 4.

---

### Task 1: the shaders of `render2d` are compiled in the repository

**Files:**
- Create: `plugins/render2d/native/shaders/compiled/{sprite.vert,tile.vert,sprite.frag}.spv.h`, `plugins/render2d/native/cmake/compile_shaders.cmake`, `plugins/render2d/native/tests/shaders_current.cmake`
- Delete: `plugins/render2d/native/cmake/embed_spirv.cmake`
- Modify: `plugins/render2d/native/CMakeLists.txt`, `src/renderer.cpp:12-14`, `tests/CMakeLists.txt`, `Spurfile`
- Docs: `docs/reference/plugins/render2d.md:177`, `docs/reference/contributor/commands.md`, `CHANGELOG.md`

**Interfaces, produces:** `cmake -DGLSLANG=<path> -DOUTPUT_DIRECTORY=<folder> -P compile_shaders.cmake` writes the three headers, with today's identifiers `SpriteVertexSpirv`, `TileVertexSpirv` and `SpriteFragmentSpirv`; `./spur shaders` runs it into `shaders/compiled/`.

The extension is `.h` because `./spur format-check` formats every tracked `.hpp`.

- [ ] **Step 1: See it fail.** `./spur dev sh -c 'mv "$(command -v glslangValidator)" /tmp/ && cmake -S cmake/tests/consumer -B /tmp/no-glslang -DOLY_BUILD_NATIVE_HOST=ON -DFETCHCONTENT_SOURCE_DIR_OLY=$PWD'`. Expected: `Could not find OLY_GLSLANG`.
- [ ] **Step 2: Write the script** from the custom command and `embed_spirv.cmake` as they are (`-V --target-env vulkan1.0`), and run `./spur shaders`.
- [ ] **Step 3: Compile from the committed headers.** `render2d` gets `shaders/compiled` as a `PRIVATE` include folder; the `find_program` and the custom commands leave its `CMakeLists.txt`.
- [ ] **Step 4: Add the test `render2d.shaders_current`**, native and not cross-compiled: it compiles into the build folder and compares the three files; on a difference it fails with `<file> is not what its shader compiles to: run ./spur shaders`. When `glslangValidator` is missing the test is registered `DISABLED`, so it shows in the ctest list.
- [ ] **Step 5: Run** Step 1's command again (configures), `PRESET=native-games ./spur check render2d` (passes), then change one constant in `sprite.frag` and run `./spur native-games-test -R '^render2d\.shaders_current$'` (fails with the message). Undo the change.
- [ ] **Step 6: Docs, then commit** `fix(render2d): build a game without glslangValidator`. `render2d.md` says who needs the tool: whoever changes a shader.

### Task 2: the CMake functions stop assuming the checkout's layout

No behaviour change: every existing test stays as it is.

**Files:**
- Create: `cmake/OlyEngineFiles.cmake`, `cmake/OlyEnvironment.cmake`
- Modify: `cmake/{OlyPlugin,OlyGame,OlyPackage,OlyToolchain,OlyOptions,OlyModule,Dependencies}.cmake`, `CMakeLists.txt`, `engine/runtime/app/CMakeLists.txt`, `engine/runtime/core/CMakeLists.txt`, `plugins/inspector_imgui/native/CMakeLists.txt`

**Interfaces, produces:**
- `oly_set_engine_file(<key> <value>)` and `oly_engine_file(<outputVariable> <key>)`, over the global property `OLY_ENGINE_FILE_<key>`; reading a key that is not set stops with `oly_engine_file: no <key>`. `oly_has_engine_file(<outputVariable> <key>)` is true or false. Keys: `APP_SCHEMA`, `LICENSE`, `TOOLCHAIN`, `SDL3_LICENSE`, `SCHEMA_COMMAND`, `SCHEMA_TOOL`. A property and not a cache entry: a value from one mode must not survive in the cache into the other.
- `oly_schema_tool` answers, in this order: the target `oly-schema`; the keys `SCHEMA_COMMAND` and `SCHEMA_TOOL` when set; the option `OLY_SCHEMA_TOOL`.
- `oly_environment` moves to `OlyEnvironment.cmake`, which has no side effect.
- `oly_check_distribution()` in `OlyPackage.cmake` holds the two `FATAL_ERROR` checks of `OLY_DISTRIBUTION`.

- [ ] **Step 1: Move** `OLY_SDL3_LICENSE`, the app schema path, the `LICENSE` path and the `toolchain.env` path to the keys. `licenses/` and `package/` stay relative to `OlyPackage.cmake`: they are installed beside it.
- [ ] **Step 2: Split the include folders.** Modules, engine plugins, generated schema folders and `oly_imgui` use `$<BUILD_INTERFACE:...>`, plus `$<INSTALL_INTERFACE:include>` where the header is installed. `oly_core`'s definition becomes `$<BUILD_INTERFACE:OLY_ENABLE_ASSERTS=${OLY_ASSERTS_ENABLED}>` and `$<INSTALL_INTERFACE:OLY_ENABLE_ASSERTS=$<IF:$<CONFIG:Release,RelWithDebInfo,MinSizeRel>,0,1>>`.
- [ ] **Step 3: Run, in one go each,** `./spur test`, `./spur games-test`, `./spur subproject-test`, `./spur subproject-package`. Expected: all pass, the same number of tests as before.
- [ ] **Step 4: Commit** `refactor(cmake): name the engine's files instead of their place in the checkout`.

### Task 3: `./spur engine-package` builds a package, and a Linux game uses it

**Files:**
- Create: `cmake/OlyInstall.cmake`, `cmake/OlyConfig.cmake.in`, `tools/release/build_engine_package.sh`, `tools/release/tests/engine_package_run.sh`, `cmake/tests/consumer/plugins/tagger/{CMakeLists.txt,tagger.oly,include/tagger/plugin.hpp,src/plugin.cpp}`
- Modify: `cmake/{OlyModule,OlyPlugin,OlyOptions,Dependencies}.cmake`, `CMakeLists.txt`, `engine/schema/codegen/CMakeLists.txt`, `cmake/tests/consumer/{CMakeLists.txt,native/main.cpp}`, `Spurfile`
- Docs: `docs/reference/contributor/commands.md`, `docs/reference/contributor/repository.md`

**Interfaces, produces:**
- `option(OLY_INSTALL "Install rules of the engine package" OFF)`; on, it also sets `SDL_INSTALL` on and `SDL_INSTALL_CPACK` off.
- `oly_install_library(<target> <include folder>)`, `oly_install_headers(<folder>)`, `oly_install_package(<platform>)`. The schema modules, tests, fixtures and the web host are not installed. `oly_imgui` is exported as `oly::imgui_backend`.
- `sh tools/release/build_engine_package.sh <platform> <version> <out folder>` writes `<out folder>/oly-<version>-<platform>.tar.gz`. It runs in the image, or on the Windows host, that has the compiler.
- `./spur engine-package <platform> [<version> <out folder>]`, for `linux-x64` (`dev`) and `windows-x64-msvcrt` (`windows`). Defaults: the version of `project(Oly VERSION)`, `build/engine-package`.
- `sh tools/release/tests/engine_package_run.sh <platform> <folder of the archive>`, with the `check` of `tools/oly/tests/assert.sh`; `./spur engine-package-test <platform>` builds and runs it.

- [ ] **Step 1: Write `engine_package_run.sh`** with these checks, for the consumer fixture, once with `-DFETCHCONTENT_SOURCE_DIR_OLY=<checkout>` and once with `-Doly_DIR=<extracted>/lib/cmake/Oly`, the two at the same time:
  - each prints `consumer ok`, and in package mode `<build>/_deps/oly-src` does not exist
  - `consumer --info` prints `<engine version> <commit>`, the same line in both modes
  - the plugin `tagger` (`oly_add_plugin`, `PLUGINS essentials2d`, a `.oly` with a struct that a component of the fixture names) is installed in both modes
  - Debug, `consumer --break-contract` (`world.advanceChangeTick(0)`) stops with `advanceChangeTick count=0`; in Release it prints `consumer ok`
  - `RelWithDebInfo` links `liboly_app.a`, and `Debug` links `liboly_appd.a`
  - a template game (`oly new` from the checkout) passes `ctest` in both modes
  - the `package` fixture with `OLY_DISTRIBUTION=ON` installs in package mode, and its `LICENSES.txt` holds `Oly`, `SDL3` and `GCC RUNTIME LIBRARY EXCEPTION`
  - `addr2line` on `oly::app::Engine::frame` in the Release game answers `engine.cpp:<line>`
  - `grep -rlF` for the checkout's path and for the two build folders over the extracted package finds nothing
  - `find_package(Oly CONFIG REQUIRED COMPONENTS render2d)` works, and `COMPONENTS nope` stops with `Oly has no plugin nope`
- [ ] **Step 2: Run** `./spur engine-package-test linux-x64`. Expected: FAIL, no archive.
- [ ] **Step 3: Write the install rules.** The layout is §5.1 of the spec, with `share/oly/licenses/` for the single files that `LICENSE` and `SDL3_LICENSE` point to, and `licenses/` and `package/` in `lib/cmake/Oly/`. `OlyPlugins.cmake` is generated from the `OLY_PLUGINS` registry and sets `SCHEMA`, `DEPENDENCIES`, `TARGET`, `ENGINE`, `INSTALL` and `LICENSE` of each engine plugin; the file paths are relative to the prefix.
- [ ] **Step 4: Write `OlyConfig.cmake.in`.** Dependencies: `Threads`, then SDL3 in its own prefix only (D1). It sets the keys of Task 2, `OLY_ENVIRONMENT`, `OLY_ENGINE_IS_TOP_LEVEL` off, `OLY_ENGINE_VERSION` and `OLY_ENGINE_COMMIT`, with the same cache type the source configure uses; `MAP_IMPORTED_CONFIG_*` for every exported target; calls `oly_check_distribution()` and the toolchain check with the package's `toolchain.env`. The version file is `SameMinorVersion`.
- [ ] **Step 5: Write the build script.** Two build folders under `build/engine-package/<platform>/`, Debug and Release, one prefix. Options: `OLY_INSTALL=ON OLY_BUILD_NATIVE_HOST=ON OLY_BUILD_TESTS=OFF OLY_BUILD_BENCH=OFF OLY_BUILD_GAMES=OFF OLY_WERROR=OFF CMAKE_DEBUG_POSTFIX=d CMAKE_INSTALL_LIBDIR=lib`, Release with `-O3 -DNDEBUG -g`, both with `-ffile-prefix-map=<checkout>=oly`. The prefix map must be added to the flags of the MinGW toolchain file, not replace its `-D__USE_MINGW_ANSI_STDIO=1`. It removes `lib/pkgconfig`, writes `LICENSES.txt`, and stops with `the engine's commit is unknown` when git cannot read the checkout (in the container, `safe.directory` goes through `GIT_CONFIG_COUNT`).
- [ ] **Step 6: Run** `./spur engine-package-test linux-x64`. Expected: every check `ok`. Then `./spur test -R '^oly\.'` and `./spur subproject-test native`.
- [ ] **Step 7: Commit** `feat(cmake): install the engine as a CMake package`.

### Task 4: a package that does not fit refuses itself

**Files:**
- Create: `cmake/OlyPackageCheck.cmake`, `cmake/tests/package_check.cmake`
- Modify: `cmake/OlyConfig.cmake.in`, `cmake/OlyInstall.cmake`, `cmake/OlyToolchain.cmake`, `toolchain.env`, `cmake/tests/toolchain/fixture.env`, `CMakeLists.txt` (test list), `tools/release/tests/engine_package_run.sh`
- Docs: `docs/reference/cmake.md`, `docs/reference/errors.md`, `CHANGELOG.md`

**Interfaces, produces:**
- `GLIBC_PACKAGE_MINIMUM=2.38` in `toolchain.env`.
- `oly_probe_compiler(<prefix>)`: preprocesses `#include <cstdlib>` with the consumer's compiler and `CMAKE_CXX_FLAGS`, and sets `<prefix>_MACROS`, the text of `-dM -E`.
- `oly_package_refusal(<outputVariable> PLATFORM <platform> GLIBCXX_RELEASE <n> GLIBC_MINIMUM <v> MACROS <text> [ENABLE_ASSERTS <value>] [SYSTEM_SDL3])`: empty, or the reason. It reads only its arguments, so a script-mode test drives it.

| Case | Reason |
|---|---|
| `__EMSCRIPTEN__` | `a web game builds the engine from source` |
| `_MSC_VER`, or no `__GLIBCXX__` | `it needs GCC's standard library (libstdc++)` |
| no `__x86_64__`; or `__linux__` or `_WIN32` not matching the platform | `it is built for <platform>` |
| `_WIN32` with `_UCRT` and `msvcrt`, or without it and `ucrt` | `it uses the C runtime <msvcrt\|ucrt>, and this compiler the other one` |
| `_GLIBCXX_RELEASE` below the builder's | `it needs GCC <n> or newer` |
| glibc below the minimum | `it needs glibc 2.38 or newer, and this system has <v>` |
| `OLY_ENABLE_ASSERTS` not empty | `OLY_ENABLE_ASSERTS=<value> needs the engine compiled with it` |
| `OLY_USE_SYSTEM_SDL3` on | `OLY_USE_SYSTEM_SDL3 needs the engine compiled against that SDL3` |

- [ ] **Step 1: Write the cases** `oly.cmake.package_check.<name>`, one per row plus `fits_linux`, `fits_msvcrt`, `fits_ucrt` and `gcc_14_2_fits_a_14_4_package`, in the form of `cmake/tests/toolchain.cmake`. Run `./spur test -R package_check`. Expected: FAIL.
- [ ] **Step 2: Implement.** On a refusal `OlyConfig` prints `-- Oly <version>: the prebuilt package is not used: <reason>`, sets `${CMAKE_FIND_PACKAGE_NAME}_FOUND` to `FALSE` and the same text as `_NOT_FOUND_MESSAGE`, and defines nothing. The toolchain check runs after the refusals.
- [ ] **Step 3: The SDL3 conflict.** When `SDL3::SDL3-static` or `SDL3::SDL3` exists before `OlyConfig` loads its own, `FATAL_ERROR`: `the game already has an SDL3 target, and the prebuilt Oly brings its own: configure with -DOLY_USE_SYSTEM_SDL3=ON to build the engine against yours`. A second `find_package(Oly)` in the same project is not that case: it returns early when `oly::core` exists.
- [ ] **Step 4: Add to `engine_package_run.sh`:** Release with `-DOLY_ENABLE_ASSERTS=1` and a consumer that declares its own SDL3; the first prints the reason and builds from source (`FETCHCONTENT_SOURCE_DIR_OLY` would skip the package, so the fixture takes its `GIT_REPOSITORY` and `GIT_TAG` from `-DOLY_TEST_REPOSITORY=file://<checkout>` and `-DOLY_TEST_TAG=<HEAD>`: this run needs the change committed), the second stops with the message. `find_package(Oly)` twice configures. The highest `GLIBC_` symbol version of the linked template game is not above `GLIBC_PACKAGE_MINIMUM`.
- [ ] **Step 5: Run** `./spur test -R '^oly\.cmake'` and `./spur engine-package-test linux-x64`. Expected: PASS.
- [ ] **Step 6: Docs, then commit** `feat(cmake): refuse a prebuilt engine that does not fit the compiler`.

### Task 5: the MSVCRT package

**Files:** Modify `cmake/OlyConfig.cmake.in`, `cmake/OlyInstall.cmake`, `tools/release/build_engine_package.sh`, `tools/release/tests/engine_package_run.sh`.

- [ ] **Step 1: Run** `./spur engine-package-test windows-x64-msvcrt`. Expected: FAIL in the schema command.
- [ ] **Step 2: Implement** D2 in `OlyConfig`: `SCHEMA_COMMAND` is `${CMAKE_CROSSCOMPILING_EMULATOR};<prefix>/bin/oly-schema.exe` on a cross-build and the plain path otherwise.
- [ ] **Step 3: Make the checks run on Windows:** the games run under `wine` with `SDL_VIDEO_DRIVER=dummy`; `x86_64-w64-mingw32-addr2line`; no glibc check. Add: the Linux package given to the cross-build is refused with `it is built for linux-x64`, and the MSVCRT one given to a Linux build with `it is built for windows-x64-msvcrt`.
- [ ] **Step 4: Run** both `engine-package-test` platforms. Expected: PASS.
- [ ] **Step 5: Commit** `feat(cmake): cross-build the Windows engine package`.

### Task 6: `OLY_USE_SYSTEM_SDL3`

**Files:** Modify `cmake/{OlyOptions,Dependencies,OlyPackage}.cmake`, `engine/environments/native/host/CMakeLists.txt`, `plugins/{sdl_renderer,render2d}/native/CMakeLists.txt`, `tools/release/tests/engine_package_run.sh`. Docs: `docs/reference/cmake.md`, `docs/reference/limits.md`, `CHANGELOG.md`.

**Interfaces, produces:** `option(OLY_USE_SYSTEM_SDL3 "Build against an installed SDL3 instead of the fetched one" OFF)`; `OLY_SDL3_TARGET`, `CACHE INTERNAL`: `SDL3::SDL3-static` when it exists, else `SDL3::SDL3`. The three `CMakeLists.txt` and `oly_imgui` link that. `OLY_INSTALL` with this option stops: `the engine package bundles its own SDL3`.

- [ ] **Step 1: Write the checks**, for Linux: SDL3 from the fetched source, installed once static and once shared into two temporary prefixes. The template game builds from source against each with `CMAKE_PREFIX_PATH`, passes `ctest`, and has no `_deps/sdl3-src`. `OLY_DISTRIBUTION=ON` with the shared one: the installed `package/` holds `libSDL3.so.0`, and the game starts from another folder with the prefix moved away. Run: FAIL.
- [ ] **Step 2: Implement.** `find_package(SDL3 3.2 CONFIG REQUIRED)`, skipped when the game already has an SDL3 target. In a distribution with a shared SDL3: `install(IMPORTED_RUNTIME_ARTIFACTS ...)` into `package`, and `INSTALL_RPATH $ORIGIN` on Linux. The license is `share/licenses/SDL3/LICENSE.txt` of the SDL3 found, or the file in the new cache entry `OLY_SDL3_LICENSE_FILE`; with neither, the distribution stops and names that entry.
- [ ] **Step 3: Run** `./spur engine-package-test linux-x64` and `PRESET=native-games ./spur check native_host`. Expected: PASS.
- [ ] **Step 4: Docs, then commit** `feat(cmake): build the engine against an installed SDL3`. `limits.md`: an SDL3 other than the fetched release is untested.

### Task 7: the template and `oly`

**Files:**
- Modify: `templates/game/common/CMakeLists.txt`, `tools/oly/Spurfile`, `tools/oly/tests/{configure_test,docker_test,doctor_test}.sh`
- Create: `tools/oly/tests/engine_package_test.sh`
- Docs: `docs/reference/{cli,game-template}.md`, `docs/how-to/upgrade-the-engine.md`, `CHANGELOG.md`

**Interfaces, produces:**
- Template: `FIND_PACKAGE_ARGS ${OLY_VERSION} EXACT CONFIG NAMES Oly` as the last argument of `FetchContent_Declare(oly ...)`.
- `_engine_package_platform`: `linux-x64`; `windows-x64-msvcrt` for a cross-build; on a Windows host, `windows-x64-ucrt` when `g++ -dM -E` on `<cstdlib>` defines `_UCRT`, else `windows-x64-msvcrt`.
- `_select_engine`: sets `_source` and `_package_config`, one of them empty or both. `_build_native` and `_package` pass `"-DFETCHCONTENT_SOURCE_DIR_OLY=$_source"` and `"-Doly_DIR=$_package_config"` on every configure; `_build_web` passes `-Doly_DIR=`.
- The package folder is `${OLY_PACKAGE_DIR:-$OLY_TOOLS_DIR/package/<platform>}`. `OLY_PACKAGE_DIR` is set by the images only; when it is set and has no `lib/cmake/Oly/OlyConfig.cmake`, the task fails and does not download.

| Mode | `_source` | `_package_config` |
|---|---|---|
| `OLY_ENGINE_DIR` or `OLY_ENGINE_SOURCE_DIR` set | that folder | empty |
| pinned, no `FIND_PACKAGE_ARGS` in the game's `CMakeLists.txt` | empty | empty, and it prints `this game builds the engine from source: see "Use the prebuilt engine" in upgrade-the-engine.md` |
| pinned | empty | `<package folder>/lib/cmake/Oly` |

- [ ] **Step 1: Write the tests**, with the stub `cmake` of `configure_test.sh` and a `file://` release:
  - each row of the table passes exactly its two arguments
  - the package is downloaded once: a second build runs with `OLY_RELEASE_URL` pointing nowhere
  - `OLY_TOOLS_DIR` in a folder named `joão silva`: the argument stays one word
  - a cut archive exits 1, names the URL, and leaves neither the package folder nor a `.download-*`; the next run with a good archive works
  - a Windows host (stubs of `uname` and `g++`) asks for `ucrt` with `_UCRT` defined and `msvcrt` without
  - a web game downloads no package
  - `doctor` prints `ok       engine package linux-x64 0.1.0 (the next build downloads it)`, then `(present)` after a build, and nothing about it in local mode, outside a game or for a web game
- [ ] **Step 2: Run** `./spur oly-tools-test`. Expected: the new cases FAIL.
- [ ] **Step 3: Implement.** The download follows `install_tools` of the launcher: a folder beside the final one, relative `tar` paths, `mv` of the whole folder, a complete one from a parallel run stays.
- [ ] **Step 4: Run** `./spur oly-tools-test`. Expected: PASS.
- [ ] **Step 5: Add the mode switch to `engine_package_run.sh`** (Linux), with the real `oly`, a `file://` release and one game folder: built from source by a `CMakeLists.txt` without the line; then, in the same `build/cmake`, pinned with the line; then local mode; then pinned. After each: `oly_DIR` and `FETCHCONTENT_SOURCE_DIR_OLY` in `CMakeCache.txt` name the mode, and `ctest` passes. The pinned release tree comes from `oly-tools` packed by `package_tools.sh` and the archive just built.
- [ ] **Step 6: Run** `./spur engine-package-test linux-x64` and `./spur consumer-test native`. Expected: PASS.
- [ ] **Step 7: Docs, then commit** `feat(oly): build a desktop game with the prebuilt engine`. `upgrade-the-engine.md` gains "Use the prebuilt engine", with the line to add to an existing game.

### Task 8: the release builds, tests and publishes the packages

**Files:** Modify `Spurfile` (`stage`, `staged-docker`, `_staged_run`), `tools/release/{build_images.sh,Dockerfile.tools,staged_consumer_test.sh}`, `tools/release/tests/package_test.sh`, `.github/workflows/release.yml`. Docs: `docs/how-to/contributor/cut-a-release.md`.

- [ ] **Step 1: Write the expectations.** `package_test.sh`: the assets include `oly-<version>-linux-x64.tar.gz` and `oly-<version>-windows-x64-msvcrt.tar.gz`. `staged_consumer_test.sh`: `OLY_ENGINE_SOURCE_DIR` is required for `web` and refused for `native`; a native game must have `$OLY_HOME/versions/<version>/package/` in the `oly_DIR` of its cache and no `_deps/oly-src`. Run `./spur stage 0.2.0` and `./spur release-test`. Expected: FAIL.
- [ ] **Step 2: Implement `stage` and the images.** `stage` calls `engine-package` for the two Docker platforms. `Dockerfile.tools` copies `oly-package/` to `/oly-package` and sets `OLY_PACKAGE_DIR`; `build_images.sh` fills it with `linux-x64` for `dev` and `windows-x64-msvcrt` for `windows`. The `wasm` image gets neither the folder nor the variable, so the package part is a second Dockerfile stage chosen with `--target`.
- [ ] **Step 3: `staged-docker`** exports `OLY_ENGINE_SOURCE_DIR` for the web game only, and checks both native games as in Step 1.
- [ ] **Step 4: Run** `./spur stage 0.2.0`, `./spur release-test`, `./spur staged-test 0.2.0`. Expected: PASS. Record in the commit message the size of each archive and how much the two images grew.
- [ ] **Step 5: The workflow.** `engine` gains `engine-package-test linux-x64` (`dev`) and `engine-package-test windows-x64-msvcrt` (`windows`), so `TASK` is split into words. The `windows` job, before its staged test, runs `build_engine_package.sh windows-x64-ucrt` into the staged tree and `engine_package_run.sh windows-x64-ucrt`, then uploads the archive as the artifact `engine-package-ucrt`; `publish` downloads it into `download/v<version>/`. The UCRT run also proves that the MSVCRT package is refused there, and the MSVCRT run in Docker that the UCRT rule is (through Task 4's cases).
- [ ] **Step 6: Commit** `feat(release): publish the prebuilt engine`.
- [ ] **Step 7: Ask the user** to push the branch and start the `release` workflow with `dry_run`: it is the only run of the UCRT package. The task closes when the `windows` job is green.

### Task 9: the Enxame gate and the explanation pages

**Files:**
- Create: `games/enxame/tests/engine_package_gate.sh`, `docs/how-to/use-the-engine-without-oly.md`
- Modify: `games/enxame/CMakeLists.txt` (the `FIND_PACKAGE_ARGS` line), `docs/reference/benchmarks/enxame/README.md`, `docs/explanation/architecture/{publishing,decisions}.md`, `docs/reference/limits.md`, `docs/README.md`, `CLAUDE.md`, `README.md`, `CHANGELOG.md`

- [ ] **Step 1: Write the gate** from `package_gate.sh`: `engine_package_gate.sh linux|windows <folder of the archive>` builds the Enxame from the checkout and against the package, in `Debug` and in `Release`, and compares the `worldHash` of the runs that script lists (S1, S2, S3, S5, S6, S7, S8, S8w), with 1 and 8 threads, and S4's exit code. It fails when S8 gives the hash of an empty world, and when the package build has `_deps/oly-src`. The scenarios of one platform run four at a time: a hash does not depend on the load.
- [ ] **Step 2: Run** `./spur dev sh games/enxame/tests/engine_package_gate.sh linux build/engine-package` and the `windows` one. Expected: every line `ok`. Record the result in the Enxame's benchmark page.
- [ ] **Step 3: Write the docs** of §6 of the spec. The how-to covers `find_package(Oly)` with `CMAKE_PREFIX_PATH`, the cross-build with `-Doly_DIR` (D1), the components and `OLY_USE_SYSTEM_SDL3`. `limits.md`: the row `7c` leaves; the web builds from source; glibc 2.38; a plain MinGW gets the MSVCRT package; a Release with asserts builds from source. `publishing.md`: the tag stays the C++ source, and is no longer the only way a game gets the engine. `decisions.md`: one row per choice of §4, and the dropped private repository.
- [ ] **Step 4: Run the closing checks,** the independent ones at the same time: `./spur test`, `./spur games-test`, `./spur windows-test`, `./spur subproject-test`, `./spur consumer-test`, `./spur format-check`, `./spur dev python3 -I tools/check_links.py --root .`. Expected: PASS.
- [ ] **Step 5: Commit** `docs: a game gets the engine prebuilt`.

## Gate

| Gate of the spec | Task |
|---|---|
| 1. The two modes give the same game | 3, 5, 8 (UCRT) |
| 2. The Enxame in package mode | 9 |
| 3. Debug keeps its contracts | 3, 4 |
| 4. A plugin in the game's repository | 3 |
| 5. The modes do not leak | 7 |
| 6. Package hygiene | 3, 4, 5 |
| 7. `OLY_USE_SYSTEM_SDL3` | 6 |
| 8. Nothing else moved | 2, 9 |

The 7b check by hand, the packaged Enxame opened from Explorer on Windows, is still open and does not block this plan.
