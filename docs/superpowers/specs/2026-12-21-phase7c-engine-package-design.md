# Oly — phase 7c: the engine as a prebuilt CMake package — design

Date: 2026-12-21. Written on `develop` at `c378578`. Third part of roadmap phase 7 (`2026-11-24-aaa-roadmap-design.md`,
called *the roadmap* below). It replaces the 7c of §10 of `2026-12-17-phase7b-distribution-design.md` (called *7b*
below), which made the repository private and changed its license (§4).

Marking as in the roadmap: **[user decision]**, **[author decision]**, **[fact]**, **[inference]**, **[hypothesis]**.

Order: 7c starts after 7b is implemented and closed **[user decision]**. On `c378578` only 7b's spec and plan exist
(`a1bf53f`, `6699e41`): there is no `oly package`, no `DEV_PLUGINS` and no `OLY_DISTRIBUTION` **[fact]**. This design
assumes 7b as its spec describes it. Where 7b's implementation differs, 7c's plan follows the code and says so.

**Revision of 2026-12-22.** 7b is implemented, and this design was read against `61741a7` and tried in a throwaway copy:
a package for Linux and one cross-built for Windows, and a template game built and run against each. Where this list and a
section below disagree, this list wins.

1. **Shaders are compiled once, in the repository [user decision].** `plugins/render2d` calls `find_program(glslangValidator
   REQUIRED)`, so every native game built from source stops at configure without that tool, with or without `render2d`
   **[fact: reproduced]**. The three SPIR-V headers are committed, and a test compiles the shaders again and compares. It
   comes first, because the next release's `windows` job installs no `glslangValidator` **[inference: it would stop there]**.
2. **The compiler rule of §5.1 compares major versions of libstdc++ [user decision].** The images have GCC 14.4, and the
   exact rule would refuse the 14.2 of Ubuntu 24.04 and Debian 13. `_GLIBCXX_RELEASE` is what is compared, so Clang with
   libstdc++ passes and libc++ does not **[author decision]**.
3. **The staged test of a native game does not set `OLY_ENGINE_SOURCE_DIR` [user decision].** `FETCHCONTENT_SOURCE_DIR_OLY`
   comes before `find_package` in `FetchContent` **[fact]**, so the test would build from source and pass without the package.
4. **The package carries what 7b added [user decision]:** the engine's commit and version for `buildInfo()`, the license
   files, the license of each plugin and `cmake/package/split_symbols.cmake`. §5.3's registry gains the plugin's license.
5. **`oly` passes `-Doly_DIR=<package>/lib/cmake/Oly`, and neither `CMAKE_PREFIX_PATH` nor
   `FETCHCONTENT_TRY_FIND_PACKAGE_MODE` [author decision].** `FetchContent` calls `find_package(oly NAMES Oly)`, so the
   variable is `oly_DIR`, not the `Oly_DIR` of §5.5. The MinGW toolchain file looks for packages only under its own root, so
   a prefix path is not found there **[fact]**. The mode is not needed: a source directory already wins over the package, and a
   web game gets an empty `oly_DIR` and a package that refuses Emscripten.
6. **The Docker cross-build runs the package's `oly-schema.exe` under `CMAKE_CROSSCOMPILING_EMULATOR` [author decision]**, as
   the source build does today, instead of the Linux one of §5.3.
7. **The glibc risk of §8 is confirmed [fact].** The static SDL3 uses `strlcpy` and `__isoc23_*`, both of glibc 2.38. The
   package is refused below 2.38.
8. **A refusal says why.** A package that did not load in the trial fell back to source in silence. `OlyConfig` prints the
   reason, and the staged tests fail when a game was built from source.
9. **Gate 6 looks for the checkout and the build folders.** The `-g` information also names the compiler's own headers
   (`/usr/include`, `/usr/local/include/c++`), which are not project paths and stay.
10. `oly doctor` reports a package that is not there yet as `ok ... (the next build downloads it)`: a status other than `ok`
    would stop `oly build`, which runs the same checks.

Measured in the trial: `linux-x64` with both configurations is 475 MB, 107 MB as `.tar.gz`; the
consumer fixture built against it in 14 s, with no engine source compiled.

## 1. Intent

A game developer gets the engine as an ordinary CMake library. Two things change for them **[user decision]**:

- **Prebuilt binaries.** A game no longer compiles the engine, SDL3 and Dear ImGui on every fresh configure: `oly`
  downloads the engine compiled for the platform, in Debug and in Release.
- **Standard `find_package`.** `find_package(Oly)` finds an installed engine, with or without the `oly` launcher, as it
  finds SDL3. A game can be built with a bare `cmake -DCMAKE_PREFIX_PATH=<package>` **[author decision]**.

The repository stays public and the license stays MIT **[user decision]**. Building from source stays possible, and it is
what local mode and the web use.

Today a game gets the engine only as source: its `CMakeLists.txt` fetches the tag with `FetchContent`
(`templates/game/common/CMakeLists.txt`), and nothing in the engine has an `install()` rule **[fact]**. The game already
owns `main` (`runGame`), so the engine is a library and not a host. This phase changes how the game gets the engine, not
who drives the loop.

## 2. Goals, non-goals, anti-goals

Goals:

- One package per native toolchain: `linux-x64`, `windows-x64-msvcrt` (the Docker cross-build) and `windows-x64-ucrt`
  (MSYS2 UCRT64, the Windows host) **[user decision]**. Each holds the engine and its plugins in Debug and
  Release, the public headers, SDL3 and Dear ImGui, `oly-schema`, the schemas and the CMake functions a game calls.
- A game's `CMakeLists.txt` is the same in both modes. It uses the package when one is found and the source otherwise,
  and it needs no edit to change mode.
- `oly build`, `oly test`, `oly run` and `oly package` of a pinned native game use the package.
- A plugin in a game's own repository (`oly_add_plugin`) builds the same way against the package and against the source.

Non-goals:

- vcpkg and Conan **[user decision]**. A port or recipe can use this phase's `install()` rules later, without an engine
  change.
- A prebuilt engine for the web **[user decision]**. A web game keeps compiling the engine with Emscripten. The roadmap's
  rule 2 allows it.
- Shared libraries and an export macro **[author decision]**. The ECS is templates in public headers, and each exported
  symbol would need the macro. The libraries stay static, as they are today.
- MSVC: that is 7d. It will add one more variant to this package.
- Renaming the targets to `Oly::Oly` **[author decision]**. They stay `oly::<module>` and `oly::<plugin>` (§5.2).

Anti-goals (the phase fails even if it works):

- A game behaves differently with the package and with the source in the same configuration: same scenario, different
  world hash.
- An existing game that does not edit its `CMakeLists.txt` stops building.
- Local mode (`OLY_ENGINE_DIR`) builds against a package instead of the checkout, or the reverse after switching modes.
- Something in the package has a path of the machine that built it (`/src`, `/oly`, the CI workspace).
- The engine's libraries in the package are compiled with other definitions than a source build of the same
  configuration (7b's anti-goal, which this phase relies on).

## 3. Constraints

- **[fact]** `oly_add_game` and `oly_add_plugin` read a registry of global properties that `_oly_add_plugin_target` fills
  while the engine's `plugins/` are configured (`OLY_PLUGIN_SCHEMA_<p>`, `_DEPENDENCIES_`, `_TARGET_`, `_ENGINE_`,
  `_INSTALL_`; `cmake/OlyPlugin.cmake`, `cmake/OlyGame.cmake:78`). With a package there is no such configure, so the
  package has to carry the registry.
- **[fact]** A plugin's generated header depends only on the app schema and the schemas of its dependencies, not on the
  game (`cmake/OlyPlugin.cmake`, the `add_custom_command` of `_oly_add_plugin_target`). Engine plugins can be compiled once.
- **[fact]** Paths relative to the engine root: `OLY_SCHEMA_TOOL` defaults to `${PROJECT_SOURCE_DIR}/build/...`
  (`cmake/OlyGame.cmake:2`), and the toolchain check reads `${PROJECT_SOURCE_DIR}/toolchain.env`
  (`cmake/OlyToolchain.cmake:71`).
- **[fact]** `OLY_ASSERT` follows the `OLY_ENABLE_ASSERTS` definition, which `oly_core` sets `PUBLIC` from the cache
  option of the same name, empty meaning 0 for `Release`, `RelWithDebInfo` and `MinSizeRel` and 1 otherwise
  (`engine/runtime/core/CMakeLists.txt:2`, `cmake/OlyOptions.cmake:45`, `docs/reference/cmake.md`). If a game and the
  engine disagree, the ECS templates in the game check their contracts and the compiled engine code does not. A Debug
  game needs a Debug engine.
- **[fact]** SDL3 is fetched and linked statically (`SDL3::SDL3-static`), and Dear ImGui is fetched and compiled into
  `oly_imgui`. Both happen only with `OLY_BUILD_NATIVE_HOST` (`cmake/Dependencies.cmake`).
- **[fact]** The Windows cross-build in Docker uses Debian's MinGW with the posix thread model and MSVCRT
  (`cmake/toolchains/mingw-w64.cmake`). The `windows` release job builds on the host with MSYS2 UCRT64, GCC and
  libstdc++ (`.github/workflows/release.yml:226`).
- **[inference]** Static C++ libraries need the same C runtime and the same standard library as the game that links them.
  llvm-mingw uses libc++ by default, so it would not serve a GCC UCRT64 game.
- **[fact]** CMake 3.24 added `FIND_PACKAGE_ARGS` to `FetchContent_Declare`. The engine already requires 3.25.
- **[fact]** The template's `CMakeLists.txt` reads `OLY_VERSION` from `oly.env`, and `oly` passes
  `FETCHCONTENT_SOURCE_DIR_OLY` on every configure, empty outside local mode, so that a value left in the cache does not
  keep building a checkout (`docs/explanation/architecture/publishing.md`, Local mode).
- **[fact]** The release images have the linux-x64 `oly-tools` baked at `/oly-tools` (`tools/release/Dockerfile.tools`).

## 4. Approaches

**What changes from 7b's §10.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| a | 7b's 7c: a private repository, a new license, headers and compiled libraries only | protects the source; reopens the publishing decision, the license, and where releases and images are published | rejected **[user decision]** |
| b | Public, MIT, and a standard CMake package with prebuilt binaries, beside the source | the ecosystem's usual model (SDL3); one more artifact per platform for the release to build and test | **chosen [user decision]** |

**Variants.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| 1 | Debug and Release, `linux-x64` and `windows-x64`; the web compiles from source | the gain where most work happens; the web falls back to source with no change to the game | **chosen [user decision]** |
| 2 | The same, plus the web | a faster Emscripten build; the release CI doubles | rejected |
| 3 | Release only | the daily Debug loop would still compile the engine, which cancels the main gain | rejected |

**vcpkg and Conan.** In scope, or later. Later **[user decision]**: they add nothing to the gain asked for, and a port
can reuse this phase's install rules.

**How SDL3 and Dear ImGui reach the game.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | Bundled in the package | one download, the tested version; conflicts with a game that brings its own SDL3 | — |
| B | From the system, `find_dependency(SDL3)` | no conflict; the developer installs SDL3 first, which is hard with MinGW on Windows, and the version is not the tested one | rejected |
| C | A by default, and `OLY_USE_SYSTEM_SDL3` when building from source | "download and build" by default; a game with its own SDL3 builds the engine against it | **chosen [user decision]** |

Dear ImGui is bundled in every case: only development plugins use it, and the game does not see it **[author decision]**.

**How a game chooses between package and source.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| i | `FetchContent_Declare(oly ... FIND_PACKAGE_ARGS)`: try `find_package`, fall back to the source | one declaration for both modes; the game does not change to switch | **chosen [author decision]** |
| ii | Two code paths in the template, chosen by a variable that `oly` passes | explicit, but every game carries the branch, and a bare `cmake` must know the variable | rejected |
| iii | `find_package(Oly REQUIRED)` only | the simplest `CMakeLists.txt`; local mode and the web would need a separate install step | rejected |

**Target names.** `Oly::Oly` as the research suggests, or the current `oly::<name>`. Keep the current names **[author
decision]**: the project forbids aliases, and a rename would change every game for no gain.

## 5. The design

### 5.1 The package

One archive per toolchain, `oly-<version>-<platform>.tar.gz` (`.zip` for Windows is the builder's call), where
`<platform>` is `linux-x64`, `windows-x64-msvcrt` or `windows-x64-ucrt`, with both
configurations installed into the same prefix **[author decision]**. CMake keeps one `OlyTargets-<config>.cmake` per
configuration in one prefix, and a multi-config generator (an IDE) gets both from one download. The Debug libraries carry
a `d` suffix (`CMAKE_DEBUG_POSTFIX`), so the two configurations do not overwrite each other.

```
oly-<version>-<platform>/
  include/                    the public headers of modules and engine plugins, and the plugins' generated schema headers
  lib/                        liboly_<m>.a and liboly_<m>d.a, the plugins, SDL3, oly_imgui
  lib/cmake/Oly/
    OlyConfig.cmake
    OlyConfigVersion.cmake
    OlyTargets.cmake, OlyTargets-debug.cmake, OlyTargets-release.cmake
    OlyPlugins.cmake          the plugin registry (§5.3)
    OlyGame.cmake, OlyPlugin.cmake, OlyWarnings.cmake, OlyToolchain.cmake, ...   the functions a game calls
  lib/cmake/SDL3/             SDL3's own package files, from its install
  share/oly/
    schema/app.oly, schema/<plugin>.oly
    toolchain.env
  bin/oly-schema              (.exe on Windows)
  LICENSES.txt                the engine, SDL3, Dear ImGui
```

What goes in:

- Every runtime module (`core`, `input`, `ecs`, `assets`, `app`, `capi`), the native host and every engine plugin in
  `plugins/`, development plugins included. A game in development uses the inspector and the profiler. A shipped game
  leaves them out through 7b's `DEV_PLUGINS`, at the game's own link.
- Not in it: tests, benchmarks, `engine/testing/fixture/` and its test plugins, the web host, the TypeScript code
  generator.
- The Release configuration is compiled with the flags of `--release` plus `-g`, so that a packaged game (7b §5.6) gets
  file and line inside the engine from the same libraries. `-g` does not change the generated code (7b), and gate 3
  checks the result. The libraries are larger.

`OlyConfigVersion.cmake` uses `SameMinorVersion` and the 64-bit check that CMake writes. The template asks for the exact
version in `oly.env` (§5.5). `OlyConfig.cmake`:

- Refuses the package, with a message, when the consumer is Emscripten, MSVC, a GCC below the one that built it, or a
  target other than the package's platform. It refuses through `Oly_FOUND FALSE`, so that `FetchContent` falls back to
  the source instead of stopping the configure **[author decision]**.
- Maps `RelWithDebInfo` and `MinSizeRel` to Release, and any other configuration to Debug (`MAP_IMPORTED_CONFIG_*`).
- Exports `OLY_ENABLE_ASSERTS` as a generator expression on the consumer's configuration, with the same rule as the
  empty default (0 for the three release types, 1 otherwise), in `$<INSTALL_INTERFACE:...>` only. The source build keeps
  today's plain value. A game that sets `OLY_ENABLE_ASSERTS` to anything other than empty gets the package refused, and
  falls back to source, where the option works as today **[author decision]**: a checked release needs an engine compiled
  with asserts, and the package has none.
- Finds SDL3 in its own prefix only (`find_dependency(SDL3 CONFIG PATHS <prefix> NO_DEFAULT_PATH)`), so a system SDL3
  never replaces the tested one.
- If `SDL3::SDL3-static` or `SDL3::SDL3` already exists when it runs, it fails with a message naming
  `OLY_USE_SYSTEM_SDL3` and source mode (§5.4). It does not fall back silently: two SDL3s in one link is a bug of the
  game, not something to work around.
- Accepts `COMPONENTS` with plugin names. A component is found when that plugin is in the package. All the targets are
  loaded anyway, because there is one export set.
- Sets what the source configure sets for a game: `OLY_ENVIRONMENT`, `OLY_ENGINE_IS_TOP_LEVEL` off, `OLY_SCHEMA_TOOL`
  pointing to `bin/oly-schema`, and the toolchain file read from `share/oly/toolchain.env`.

### 5.2 Targets

The exported names are today's aliases: `oly::core`, `oly::ecs`, `oly::render2d`, and so on. Inside the export set the
real targets (`oly_core`, `oly_render2d`) get `EXPORT_NAME`, so `oly::<name>` is the same name in both modes and a game's
`target_link_libraries` does not change. SDL3 keeps its own `SDL3::` names. `oly_imgui` is exported as
`oly::imgui_backend` **[author decision: the name is the builder's to settle]**.

A module's `include` directory becomes `$<BUILD_INTERFACE:...>` / `$<INSTALL_INTERFACE:include>`. The same applies to the
generated schema headers of the plugins.

### 5.3 The plugin registry and the CMake functions

`OlyPlugins.cmake` is generated when the package is installed. For each engine plugin it holds one call to an internal
function that sets the same global properties `_oly_add_plugin_target` sets: the schema file (now under
`share/oly/schema/`), the plugin dependencies, the imported target, the engine flag and the install header **[author
decision]**. `oly_add_game`, `oly_plugin_order` and `oly_add_plugin` keep reading the registry as they do today and do not
know which mode filled it.

The CMake functions are installed as they are. Anything they take from `PROJECT_SOURCE_DIR` goes through one variable that
the source configure points at the checkout and `OlyConfig.cmake` points at the prefix (§3: `OLY_SCHEMA_TOOL`,
`toolchain.env`, the app schema). A desktop game in package mode does not build `oly-schema`, since it comes in `bin/`.
A plain path gets no `CMAKE_CROSSCOMPILING_EMULATOR`, so the Docker cross-build cannot run the package's
`oly-schema.exe`. There it runs the linux-x64 `oly-schema` of `oly-tools` instead. How `OlyConfig` picks between the two
is the builder's call.

### 5.4 SDL3 and Dear ImGui

- **Package.** SDL3 is built static, with today's subsystem options, and installed into the prefix with its own config
  files. `oly_imgui` is installed and exported with the engine.
- **Source, default.** Unchanged: `FetchContent` of SDL3 and Dear ImGui.
- **Source, `OLY_USE_SYSTEM_SDL3=ON`** (a new option, off by default). `find_package(SDL3 3.2 CONFIG REQUIRED)` instead
  of the fetch. The engine links `SDL3::SDL3-static` when it exists and `SDL3::SDL3` otherwise. This allows a shared system
  SDL3, which the game then ships beside its executable. 7b's `LICENSES.txt` and packaging then have to handle that case,
  and the plan says how. Dear ImGui is still fetched, because its backends are compiled against the SDL3 in use.
- A system SDL3 older than the fetched release is accepted but untested. `limits.md` says so.

### 5.5 The template and `oly`

The template's `CMakeLists.txt`:

```cmake
FetchContent_Declare(oly
  GIT_REPOSITORY https://github.com/esliph/oly.git
  GIT_TAG v${OLY_VERSION}
  GIT_SHALLOW TRUE
  FIND_PACKAGE_ARGS NAMES Oly ${OLY_VERSION} EXACT CONFIG)
FetchContent_MakeAvailable(oly)
```

`oly`, for a native game:

- **Pinned.** It downloads `oly-<version>-<platform>` into `~/.oly/versions/<version>/package/<platform>/`, the same way it
  downloads `oly-tools` (extract beside, move in whole). It configures with `-DCMAKE_PREFIX_PATH=<that folder>` and
  `-DFETCHCONTENT_TRY_FIND_PACKAGE_MODE=OPT_IN`. A download that fails stops the task. It does not fall back to source
  silently, since a missing release asset is a release bug **[author decision]**.
- **Local mode.** `FETCHCONTENT_TRY_FIND_PACKAGE_MODE=NEVER` and `FETCHCONTENT_SOURCE_DIR_OLY=<checkout>`, as today.
- **On every configure** it passes `Oly_DIR` empty as well (as it does with `FETCHCONTENT_SOURCE_DIR_OLY`), so that a
  package found by an earlier pinned run does not stay in the cache after switching to local mode, and so that a checkout
  does not stay after switching back.
- **`--docker`.** The `dev` image has the linux-x64 package baked at `/oly-package`, and the `windows` image has the
  windows-x64 one, as `oly-tools` is baked today. Nothing is downloaded in the container.
- **Web.** Unchanged: always from source, with `FETCHCONTENT_TRY_FIND_PACKAGE_MODE=NEVER`.
- `oly doctor` gains one line: the package of the version is present or missing.

An existing game whose `CMakeLists.txt` has no `FIND_PACKAGE_ARGS` keeps building from source with the new `oly`
(anti-goal). The how-to says which line to add. `oly upgrade` does not rewrite the game's `CMakeLists.txt` **[author
decision]**.

### 5.6 How the package is built

- A task of `oly-tools` builds one package. It configures the engine as top level with tests, benchmarks and games off
  and the native host on, once for Debug and once for Release, installs both into one prefix, writes the license file and
  archives it. `linux-x64` builds in the `dev` image and `windows-x64-msvcrt` in the `windows` image, with the MinGW
  toolchain file. `windows-x64-ucrt` builds in the `windows` job, on `windows-latest` with MSYS2 UCRT64 and Git Bash, with
  the same compiler a game there uses **[author decision]**: llvm-mingw in Docker would be libc++ (§3).
- The `build` job builds the two Docker packages and stages them. The `windows` job builds the UCRT one, tests it, and
  uploads it as an artifact that `publish` adds to the release. The release gains three assets. A failure of the UCRT
  build stops the release, like any other job.
- `./spur stage` includes the Docker packages, so the staged consumer tests build their native games in package mode:
  `staged-linux` with the Linux and the MSVCRT packages, `windows` with the UCRT one.

### 5.7 Windows: two packages

The `windows-x64-msvcrt` package is built with Debian's MinGW (MSVCRT, posix threads, libstdc++). The `windows-x64-ucrt`
package is built with MSYS2 UCRT64's GCC. A static library built for one C runtime does not link into the other
**[inference]**, so `OlyConfigVersion.cmake` records the C runtime, and `OlyConfig.cmake` refuses a consumer with the
other one (§5.1). The game then falls back to source, which is also what happens on a host with no matching package.

`oly` chooses by the toolchain: the Docker cross-build gets `msvcrt`, and a Windows host gets `ucrt`. It reads which one
from the compiler `oly doctor` already finds (MSYS2's `ucrt64` path), and `--platform windows` with `--docker` always means
`msvcrt`. A Windows host whose MinGW is neither (a plain MSVCRT MinGW from another distribution) gets `msvcrt`.
`oly doctor` says which package it will use.

## 6. Documentation

- `docs/explanation/architecture/publishing.md`: the package in the release table and in the `oly-tools` section, the
  two modes, and the section "The engine as a subproject" split into "as a package" and "from source".
  `decisions.md`: rows for the choices of §4, and a row saying that 7b's private-repository 7c was dropped.
- A how-to, "Use the engine without `oly`": `find_package(Oly)` with `CMAKE_PREFIX_PATH`, the components,
  `OLY_USE_SYSTEM_SDL3`.
- `docs/reference/cli.md` (`doctor`, the download), the reference of `oly_add_game` (both modes), `game-template.md`.
- `docs/reference/limits.md`: the web compiles from source; a system SDL3 is untested; the minimum glibc of the Linux
  package (§8); the UCRT case (§5.7). `CLAUDE.md`'s identity paragraph says games may take the engine as a package.
- `CHANGELOG.md` `## Unreleased`.

## 7. Gate

1. **The two modes give the same game.** The consumer fixture (`cmake/tests/consumer`) and a template game build once
   from source and once from the package, on Linux, with the Windows cross-build under Wine, and on `windows-latest` with
   the UCRT package. Each prints its line, and the template game's headless run is equal in both.
2. **The Enxame in package mode.** Built against a package made from the same commit, `Debug` and `--release`, its world
   hashes for S1 to S8 and S8w equal the source build's.
3. **Debug keeps its contracts.** A death case of the consumer fixture triggers an `OLY_ASSERT` inside a compiled engine
   function (not a header template) in a Debug game against the package. The same game against Release does not stop. A
   configure with `OLY_ENABLE_ASSERTS=1` in Release falls back to source.
4. **A plugin in the game's repository.** The consumer fixture declares a plugin with `oly_add_plugin` that depends on
   an engine plugin. It builds and runs in both modes.
5. **The modes do not leak.** In one game folder: pinned, then local mode, then pinned again. Each configure uses the
   mode it names (checked by `Oly_DIR` and `FETCHCONTENT_SOURCE_DIR_OLY` in the cache, and by whether `_deps/oly-src`
   exists). A web game never finds the package.
6. **Package hygiene.** No path of the build machine in any installed file (`strings` and `grep` over the prefix). A
   consumer with an SDL3 target already defined gets the message of §5.1. `find_package(Oly COMPONENTS nope)` fails. The
   MSVCRT package is refused by a UCRT64 consumer and the UCRT package by the Docker cross-build, and each falls back to
   source.
7. **`OLY_USE_SYSTEM_SDL3`.** The source build of the consumer fixture against an SDL3 installed in the `dev` image
   builds and runs.
8. **Nothing else moved.** The engine's suites pass, `essentials3d` and WASM included. `./spur subproject-test` and
   `./spur consumer-test` pass. The staged consumer test passes on Linux and on `windows-latest`.

## 8. Risks

| Risk | Effect | Owner |
|---|---|---|
| The Linux package is compiled against glibc 2.41 headers, and glibc 2.38+ redirects some C functions to `__isoc23_*` symbols | a game built on an older host glibc fails to link **[hypothesis]** | measured in the plan, from the undefined symbols of the `.a` files; `limits.md` gets the minimum, and `OlyConfig` refuses an older glibc so the game falls back to source |
| A third native toolchain | one more build, archive and test per release; a UCRT64 package built in CI only on `windows-latest` | the `windows` job builds it, so the release fails if it cannot |
| MSYS2 updates its GCC | the UCRT package was built with a GCC newer than a developer's | `OlyConfig` refuses a consumer GCC older than the builder's; the pipeline pins MSYS2's package versions if the plan finds drift |
| A `-g` Release is large | a slower download and more disk in `~/.oly` | measured; compressed archive; accepted |
| `FIND_PACKAGE_ARGS` finds an unrelated Oly in a system prefix | a wrong engine | `EXACT` version, `oly` sets the prefix; a bare `cmake` user picks their prefix |
| 7b changes in its implementation | 5.1's Release flags and `DEV_PLUGINS` assumptions shift | 7c starts after 7b closes; the plan reads 7b's code |

## 9. Left to the builder

The names of the tasks, the archive format on Windows, the name of the ImGui target, the internal registration function
and the variable that replaces `PROJECT_SOURCE_DIR`, how `OlyConfig` reads the consumer's C runtime, standard library and
glibc, how it picks the `oly-schema` to run (§5.3), how `oly` tells a UCRT64 host from another MinGW (§5.7), the test cases
(through the `add-test-case` skill), and how the gates are scripted.
