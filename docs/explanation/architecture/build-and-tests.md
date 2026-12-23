# Build, tests and tools

[Docs](../../README.md#explanation) · [Oly architecture](README.md)

Code in `spur`, `Spurfile`, `docker-compose.yaml`, the `Dockerfile*`, `CMakePresets.json`, `cmake/` and each module's `tests/`. The tasks, services and presets one by one are in [Commands](../../reference/contributor/commands.md), and the build functions in [Repository map](../../reference/contributor/repository.md). This page explains how they fit.

## The path of a task

```mermaid
flowchart TD
  task["./spur TASK, from Git Bash on the host"] --> hostTask{"a host task?"}
  hostTask -- "images, release, stage,<br/>consumer-docker, staged-docker" --> onHost["runs on the host:<br/>docker compose build, git, oly test --docker"]
  hostTask -- "every other task" --> image{"the image of the task,<br/>or of PRESET"}
  image -- "wasm*, native-clang*, schema-tool" --> wasm["wasm<br/>emsdk, Clang, node"]
  image -- "windows*, schema-tool-windows" --> windows["windows<br/>MinGW, Wine"]
  image -- "every other preset: dev, debug-asan, debug-tsan,<br/>release, relwithdebinfo, native-games*, schema-tool-linux" --> dev["dev<br/>GCC"]
  dev & wasm & windows --> compose["docker compose --env-file toolchain.env run --rm SERVICE<br/>ccache in the volume oly-ccache"]
  compose --> again["./spur TASK again, inside the container<br/>OLY_TOOLCHAIN names the image, so it does not re-dispatch"]
  again --> checkTask["check MODULE [SUITE]: builds oly_tests_MODULE or MODULE_SUITE<br/>and runs only those tests, without the slow ones for a module"]
  checkTask --> cmake
  again --> cmake["cmake --preset PRESET<br/>build/PRESET/"]
  cmake --> ctest["ctest: doctest suites, contract_death,<br/>ts.* in node, native_host; under Wine on windows*"]
  cmake --> volumes["dev and debug-asan: build/PRESET is a Docker volume<br/>oly-build-KEY-PRESET, one pair per checkout"]
  cmake --> bench["build/PRESET/bench/*<br/>run with ./spur dev"]
  cmake --> games["the test games, as executables or .mjs + .wasm<br/>run by ctest and the boundary benchmark"]
```

A task that needs another image calls `spur` again, and that call goes through the same dispatch: `configure` on a `wasm*` preset builds `schema-tool` first, and `subproject-test`, `consumer-test` and `staged-test` run one task per environment. A task started in the wrong image stops and names both images instead of re-dispatching. [The checks of a change](../../how-to/contributor/make-a-change.md#4-verify) use the `dev` image, except `./spur games-test`, which uses the `wasm` image, and the Windows ones. The game side of the same path is in [Publishing](publishing.md#when-docker-is-used).

## Toolchain

There is no C++ toolchain on the host. Everything runs in Docker Compose services, one per image.

`toolchain.env` holds the toolchain versions in one place, and the images and the configure check read the same file ([Publishing](publishing.md#toolchainenv)). `./spur images` is the only way to build the images: it passes the versions to the Dockerfiles as build arguments, none of which has a default, so a plain `docker compose build` stops naming the missing variable.

## Presets

- **The cost ladder.** The `variant*` presets (`native-clang`, `native-clang-32`, `native-clang-32-scalar`, `native-clang-avx2`, `wasm-scalar`, `wasm-simd`) each change a single factor (compiler, pointer width, WASM target, SIMD), so a step of the ladder measures one cause ([Cost model](../cost-model.md)).
- **Sanitizers.** `debug-asan` is the default preset. `debug-tsan` builds the engine with ThreadSanitizer (`OLY_SANITIZE_THREAD`) for the suites that run threads ([Jobs](jobs.md)). The two runtimes exclude each other, so `debug-tsan` is its own preset, and `./spur tsan-test` its own task, which runs the `core`, `ecs`, `app` and `assets` suites unless given other `ctest` arguments.
- **The native host.** `OLY_BUILD_NATIVE_HOST` (default `OFF`) builds `native_host` and fetches SDL3, so the other native presets never download it; it fails at configure under Emscripten, and `OLY_BUILD_GAMES` on a native build requires it. `OLY_ENVIRONMENT` is a variable, not an option: `web` under Emscripten, `native` otherwise.
- **SDL3** is a static library with only the video, events and render subsystems. The Windows toolchain links with `-static`, so the `.exe` needs no MinGW runtime DLL and no `SDL3.dll`.
- **Where `oly-schema` runs.** The native builds, Linux and Windows, run the in-tree `oly-schema` target. The WASM builds cannot run what they compile, so they use the `schema-tool` preset's. In the cross build, CMake prefixes a target `COMMAND` with `CMAKE_CROSSCOMPILING_EMULATOR` (`wine`), so `oly-schema.exe` and every test executable run under Wine.

## The local build loop

`./spur check <module> [suite]` answers in seconds after an edit; `./spur native-games-test` is the run before a push, and CI runs the other presets ([Verify](../../how-to/contributor/make-a-change.md#4-verify)). Five choices make that so:

- **Two trees live in Docker volumes.** The `dev` and `debug-asan` trees are on a volume of the Docker VM, not on the Windows folder mounted in the container. Measured on one machine, a full ASan build went from 1201 s to 301 s and the full test run from about 11 minutes to 2.5, because the folder is slow for the many small files of a build. The cost: Windows does not see these two trees, and each checkout has a pair to manage. The presets whose output the host reads (`release`, `wasm*`, `windows*`, the staged release) stay in `./build`.
- **One compiler cache for every checkout.** ccache is in the volume `oly-ccache`, with a limit of 5 GB. Every checkout is mounted at `/app`, so the same file compiles with the same command in all of them, and a new worktree reuses what another one compiled. Before, each checkout had its own 500 MB in `build/.ccache` for all the presets: the cache was always full, and 20% of the calls hit in the main checkout and 2% in a worktree. CI keeps the cache in `build/.ccache`, one per job, because a runner saves a folder and not a volume.
- **The key.** Compose gives every checkout the project name `oly-engine` and mounts it at `/app`, so two worktrees would share one volume and mix their builds. `./spur` names the volumes after a checksum of the checkout's path (`OLY_CHECKOUT`); on Windows the path is lowercased first, because `/c/dev` and `/c/DEV` are one folder. `./spur clean` removes the pair, and a worktree that is deleted without it leaves its volumes behind (the `dev` tree is about 2 GB).
- **Ninja everywhere in `debug-asan`, and lld in `dev`.** The `dev` preset has no sanitizer and links with lld; `debug-asan` keeps the default linker and its sanitizers, because it is the build of CI and the default of `./spur test`.
- **One target per module.** `oly_add_test`, `oly_add_contract_death` and the plain-C `capi_foreign_client` add their executables to `oly_tests_<module>`, so `check` builds the tests of one module and nothing else. The label `slow` (`ecs.fuzz_vs_model`, `physics2d.determinism`, the `app.negative_compile.*` cases, which each run a build) keeps them out of `check <module>`; a suite named in `check` runs even so, and `./spur test` and CI run them all.

`check` does not show what a header of one module breaks in the others: it builds only the module's own tests, so only a full run (`./spur native-games-test`, or `./spur test` without the native host) does. ctest runs 6 tests at a time in the `dev` and `wasm` images, unless the host sets `CTEST_PARALLEL_LEVEL` (CI sets 4); the `windows` image keeps one, because Wine in parallel was not measured.

## Build functions

The functions of `cmake/` keep three rules: a module links only the modules it declares ([Modules and boundaries](modules-and-boundaries.md)), a plugin is its own target ([Plugins](plugins.md)), and a game gets its schema and its plugin list from one call, `oly_add_game` ([Schema, `oly-schema` and each game's WASM module](schema-and-codegen.md)).

`OLY_BUILD_TESTS` and `OLY_WERROR` default to `PROJECT_IS_TOP_LEVEL`, so a game that fetches the engine builds no engine test and no warning of the engine breaks the game's build.

## Tests

A `ctest` name starts with what it tests, so `-R` selects a part: `<module>.*` for a module's suites, `fixture.*` for the engine's test games, `ts.*` for the TypeScript tests, `oly.cmake.*` and `oly.lint.*` for the CMake scripts and the lints. How the tests are organized, and why:

- **One doctest suite is one executable**, registered with `oly_add_test(MODULE <m> NAME <suite> SOURCES ... [SUPPORT <dirs>])` in the module's `tests/CMakeLists.txt`, and named `<module>.<suite>` in `ctest`. A new test file must be added there; the sources of `src/*.cpp` come in by glob. To add a test, use the `add-test-case` skill ([Set up the toolchain](../../how-to/contributor/set-up-the-toolchain.md)).
- **Death tests** check that a contract violation fires `OLY_ASSERT`. `oly_add_contract_death(MODULE <m> SOURCE <file> CASES ...)` registers one `ctest` test per case, `<module>.contract_death.<case>`, each passing the case name as an argument. A replaced assert handler checks substrings of the message and exits with 0; a case that does not fire the assert fails. They are registered only with asserts enabled (`OLY_ASSERTS_ENABLED`). The handler of `OLY_ASSERT` is replaceable, which is what makes them possible.
- **Compile failures** are tests too: `app.negative_compile.<case>` builds a file that must not compile (an unknown system parameter, a write through a read-only query or resource, a `spawn` in a parallel block) and passes when the compiler's message matches.
- **Invariants.** `checkInvariants(const World&)` checks the ECS invariants I-1 and I-3 to I-16; I-2 depends on the tests' `LifeCounter`, which counts constructions and destructions and catches a moved-from object never destroyed or a double destroy. Tests call `checkInvariants` after every structural operation.
- **Fuzz against a model.** `fuzz_vs_model` compares the `World` with a trivial map. Values derive from the `Entity`, so swapped rows show up as a wrong value. `OLY_FUZZ_SEED` and `OLY_FUZZ_OPS` set the seed and the number of operations.
- **Plugins and games.** `engine/testing/` is built on `web` with the games and on `native` with the tests, so every native preset with tests builds the test plugins and their games, `fixture.*` ([Plugins](plugins.md#test-plugins)). `oly.cmake.plugin_order.<case>`, `oly.cmake.dimension.<case>` and `oly.cmake.toolchain.<case>` run CMake scripts of `cmake/tests/` in script mode, one case per test, and match the output.
- **TS tests** run in node against the real WASM module, not a mock: `ts.core.unit`, `ts.web_host.unit`, `ts.testing.wasm`.
- **Desktop tests** run SDL with `SDL_VIDEO_DRIVER=dummy`, so they need no display. `native_host.window` also checks that the X11 and Wayland drivers (Linux) or the `windows` driver are compiled in.
- **`capi.foreign_client`** is a plain C program, with no doctest, that drives an engine only through `oly*`.
- **Lints** run as `ctest` tests where Python is found, outside Emscripten and in the `wasm-games*` presets: `oly.lint.boundaries` ([Modules and boundaries](modules-and-boundaries.md#how-the-boundaries-are-enforced)) and `oly.lint.readme_example`, each with its own `_selftest`.

## The engine as a subproject, and the consumer tests

A game fetches the engine with `FetchContent` ([Publishing](publishing.md#the-engine-as-a-subproject)). Three tasks check that path, and `engine-package-test` the compiled engine ([Publishing](publishing.md#the-engine-as-a-package)):

| Task | What it checks |
|---|---|
| `./spur subproject-test` | `cmake/tests/consumer`, a CMake project outside the engine tree that fetches it from this checkout (`FETCHCONTENT_SOURCE_DIR_OLY`) and builds one game with `oly_add_game`, native and web. Each run must print `consumer ok`. It covers the subproject defaults: no tests, no benchmarks, no games, no lint, no `-Werror` |
| `./spur consumer-test` | creates a game with the game tasks of this checkout (`oly new`, local mode), for `web` and for `native`, builds and tests it. `./spur consumer-test package` packages a game and runs the package from another folder, crashing on purpose and reading the log with `oly symbolize`, on Linux and under Wine. `./spur consumer-docker`, on the host, then runs both games with `--docker`, and the native one with `--platform windows` |
| `./spur engine-package-test <platform>` | builds the engine package of a platform and, against it and from source, `cmake/tests/consumer` and the template game: both ways give the same output, a broken contract stops in `Debug`, no file of the package names a build folder, and a package that does not fit is refused with a reason |
| `./spur staged-test <version>` | the same as `consumer-test` against the tree `./spur stage <version>` built instead of the checkout: the launcher, `oly-schema` and the npm tarballs are the staged ones, served the way GitHub serves a release |

`./spur oly-tools-test` runs the shell tests of `tools/oly/` and `./spur release-test` those of `tools/release/`; neither needs an engine build. Why a release is tested this way: [Publishing](publishing.md#the-consumer-test).

## Code quality

- Warnings, formatting and style: [Code style](../../reference/contributor/code-style.md). `./spur format` formats with the `dev` image's clang-format, and `./spur format-check`, the check CI runs, fails on any tracked `.cpp` or `.hpp` it would change. From a git worktree, where the container cannot run git, pass the files: `./spur format-check $(git ls-files '*.cpp' '*.hpp')`.
- The boundary rules: [Boundary rules](../../reference/contributor/boundary-rules.md).

## Claude Code automation (`.claude/`)

- Project skills: `add-test-case` (register a suite, a `TEST_CASE` or a `contract_death` case), `add-plugin` (create an engine plugin and check that it is registered everywhere) and `bench-compare` (manual only, `/bench-compare <prefix>`: measures and records into `docs/reference/benchmarks/`).
- Agents: `spec-conformance-reviewer` (spec, invariants and `checkInvariants` coverage) and `perf-reviewer` (hot-path cost, checked in the assembly). The project's rules ask for both after a change to `table`, `archetype`, `query*`, `command_buffer` or `world`.
