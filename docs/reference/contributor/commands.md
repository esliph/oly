# Commands

[Reference](../../README.md#reference) · Why: [Build, tests and tools](../../explanation/architecture/build-and-tests.md) · Setup: [Set up the toolchain](../../how-to/contributor/set-up-the-toolchain.md)

The `./spur` tasks of the engine repository, run from Git Bash at the repository root. Every task that builds or tests runs in a Docker container; the host needs Git Bash and Docker.

## Running a task

- `./spur --list` lists the tasks, and `./spur --describe <task>` shows the help of one.
- A task that builds or tests re-runs itself in the container its preset needs ([Services](#services)). Typed inside another container, it exits with 64.
- `PRESET=<name>` chooses the preset of a task that takes one ([Presets](#presets)). The arguments after the task go to the tool it runs (`ctest` for the test tasks).
- These host variables reach the container, and one unset on the host stays unset in it: `PRESET`, `OLY_FUZZ_SEED`, `OLY_FUZZ_OPS` and `CTEST_PARALLEL_LEVEL`.
- The compiler cache is on in the `dev`, `wasm` and `windows` containers: `CCACHE_DIR` is `/ccache`, the Docker volume `oly-ccache` that every checkout shares, `CCACHE_MAXSIZE` is `5G`, and `CMAKE_C_COMPILER_LAUNCHER` and `CMAKE_CXX_COMPILER_LAUNCHER` are `ccache`. A host variable of the same name replaces each default; CI sets `/app/build/.ccache` and `500M`. `docker volume rm oly-ccache` empties the cache; `./spur clean` keeps it.
- Every build task runs at most 6 jobs.
- `test` and `check` run 6 tests at a time in the `dev` and `wasm` containers, and one at a time in `windows`. A `CTEST_PARALLEL_LEVEL` set on the host replaces the 6; CI sets 4.
- An image that has no `docker` and no `OLY_TOOLCHAIN` stops the task with exit code 69: rebuild the images with `./spur images`.
- `-x` and `-n` on the host show only the dispatch to the container. `./spur dev ./spur -x test` traces a task inside it.

## Tasks

| Task | Runs in | What it does |
|---|---|---|
| `images` | host | builds the images with the versions of `toolchain.env`; the arguments go to `docker compose build` |
| `configure` | by preset | `cmake --preset $PRESET` (default `debug-asan`); a `wasm*` preset runs `schema-tool` first |
| `build` | by preset | configures and builds `$PRESET` (default `debug-asan`) |
| `test` | by preset | builds `$PRESET` (default `debug-asan`) and runs `ctest --preset $PRESET --no-tests=error` |
| `check` | by preset | `check <module> [suite]` builds only the tests of a module, or one suite, on `$PRESET` (default `dev`), and runs them; see [Native C++](#native-c) |
| `clean` | host | removes the `dev` and `debug-asan` build volumes of this checkout |
| `native-games-test` | `dev` | `test` on a `native-games*` preset (default `native-games`) |
| `windows-test` | `windows` | `test` on a `windows*` preset (default `windows`), under Wine |
| `tsan-test` | `dev` | `test` on `debug-tsan` under ThreadSanitizer; with no argument it runs `-R '^(core\|ecs\|app\|assets)\.'` |
| `dev` | `dev` | a command, or a shell, in the `dev` container |
| `wasm` | `wasm` | a command, or a shell, in the `wasm` container |
| `windows` | `windows` | a command, or a shell, in the `windows` container |
| `format` | `dev` | clang-formats the given files or, with no argument, every tracked `.cpp` and `.hpp` |
| `format-check` | `dev` | fails when a given file, or with no argument a tracked `.cpp` or `.hpp`, is not formatted |
| `shaders` | `dev` | compiles the shaders of `render2d` into `plugins/render2d/native/shaders/compiled/`, which the build includes |
| `schema-tool` | `wasm` | builds `oly-schema` for the machine (preset `schema-tool`) |
| `ts` | `wasm` | builds `oly-schema`, configures `$PRESET` (default `wasm-games`), writes the TypeScript schema of each test game and of each test-only schema, and compiles the TypeScript |
| `games-test` | `wasm` | `ts`, then `test` on a `wasm-games*` preset (default `wasm-games`) |
| `subproject-package` | `dev` | builds, installs and checks the package of `cmake/tests/package` as a distribution: its three entries, the symbols under the build id, no `libstdc++` or `libgcc_s` at run time, and the failure of an asset folder that does not exist |
| `subproject-test` | `dev`, `wasm` | builds `cmake/tests/consumer`, a project outside the engine tree that fetches the engine with `FetchContent` |
| `oly-tools-test` | `wasm` | the shell tests of `tools/oly/` |
| `consumer-test` | `dev`, `wasm`, `windows`, host | creates a game from the template in local mode, then builds and tests it; `package` packages it and runs the package as a player would |
| `engine-package` | `dev`, `windows` | `engine-package <platform> [<version> <folder>]` compiles the engine in Debug and Release and writes `oly-<version>-<platform>.tar.gz`, which a game finds with `find_package(Oly)`; the platform is `linux-x64` or `windows-x64-msvcrt`, the folder `build/engine-package` by default |
| `engine-package-test` | `dev`, `windows` | builds the engine package of a platform, then builds and runs games against it and against the checkout, and compares them |
| `release-test` | `dev` | the shell tests of `tools/release/` |
| `release` | host | writes a version into the tree and commits it |
| `stage-npm` | `wasm` | packs `@oly/core` and `@oly/web-host` into a folder |
| `stage` | host | builds the release assets of a version into `build/release/<version>/` |
| `staged-test` | `dev`, `wasm`, host | creates, builds and tests a game from the staged release |

`subproject-test`, `consumer-test` and `staged-test` run one task per half: `subproject-native` and `subproject-web`; `consumer-native`, `consumer-package`, `consumer-package-windows`, `consumer-web` and `consumer-docker`; `staged-native`, `staged-web` and `staged-docker`. The half is the argument of the parent task (`./spur consumer-test web`).

`format` and `format-check` with no argument list the files with git, which fails in a git worktree (the container mounts only the checkout); there, pass the files.

## Services

| Service | Image | Use |
|---|---|---|
| `dev` | `Dockerfile`: `gcc`, CMake, `perf`, clang-format | native build and tests |
| `perf` | `Dockerfile`, privileged | `perf stat` |
| `wasm` | `Dockerfile.wasm`: `emscripten/emsdk`, emsdk's Clang as the native compiler, Node.js, Python | WASM, TypeScript, `oly-schema`, the cost study |
| `windows` | `Dockerfile.windows`: `debian:trixie-slim`, mingw-w64 GCC, Wine | Windows cross-build and tests under Wine |

A preset runs in `wasm` when its name starts with `wasm` or `native-clang`, or is `schema-tool`; in `windows` when it starts with `windows` or is `schema-tool-windows`; in `dev` otherwise.

## Presets

Every preset builds in `build/<preset>/`, with `OLY_WERROR=ON` except where the table says otherwise. Test executables are `build/<preset>/tests/<module>_<suite>`; benchmark executables are `build/<preset>/bench/<module>_bench_<name>`.

| Preset | Build | What for |
|---|---|---|
| `debug-asan` (default) | Debug, ASan + UBSan, asserts on, Ninja | the tests of `./spur test`, and CI |
| `dev` | Debug, no sanitizer, asserts on, Ninja and lld | `./spur check`, the loop of an edit |
| `debug-tsan` | Debug, TSan, asserts on | `./spur tsan-test`, and CI |
| `release` | Release, asserts off, tests and benchmarks | tests and benchmarks; CI runs the tests without the `slow` label |
| `relwithdebinfo` | RelWithDebInfo, asserts off, benchmarks, no tests | benchmarks under `perf` |
| `schema-tool` | Release, target `oly-schema`, no tests, `OLY_WERROR=OFF` | `oly-schema` for the machine, in the `wasm` image |
| `schema-tool-linux`, `schema-tool-windows` | the same, static: linux-x64, and windows-x64 with MinGW | the `oly-schema` of a release; `./spur stage` builds both |
| `native-clang`, `native-clang-32`, `native-clang-32-scalar`, `native-clang-avx2`, `wasm-scalar`, `wasm-simd` | Release, asserts off | the native × WASM cost ladder |
| `wasm-debug` | Debug, Emscripten | the tests in WASM |
| `wasm-games`, `wasm-games-release` | `wasm-debug` with the test games; `-release` is Release with asserts off | the engine's test games, `capi`, the TypeScript tests |
| `native-games` | `debug-asan` with the native host and the test games | the native host on Linux |
| `native-games-release` | `release` with the native host and the test games, no tests | |
| `windows`, `windows-release` | MinGW cross-build with `cmake/toolchains/mingw-w64.cmake`, the native host and the test games; `windows-release` is Release, asserts off, no tests | the native host on Windows |

The trees of `dev` and `debug-asan` are in Docker volumes, not in `build/`: `oly-build-<key>-dev` and `oly-build-<key>-debug-asan`, mounted at `/app/build/dev` and `/app/build/debug-asan`. `<key>` is a number made from the path of the checkout, so each worktree has its own pair; `OLY_CHECKOUT` carries it to Compose, and a direct `docker compose` call without it uses `default`. Windows does not see these two trees; inside the container the paths are the same (`./spur dev ./build/debug-asan/tests/<executable>`). `./spur clean` removes the pair of this checkout, and fails, with Docker's message, while a container uses it. `native-games` inherits Ninja from `debug-asan`; the other presets keep their generator.

`native-games-test` takes only `native-games*` presets, `windows-test` only `windows*` presets, and `ts` and `games-test` only `wasm-games*` presets; another preset exits with 64. The first configure of a `native-games*` or `windows*` preset fetches SDL3.

## Engine options

The presets set these CMake options. The options a game sets are in [CMake](../cmake.md#options).

| Option | Default | What it does |
|---|---|---|
| `OLY_WERROR` | `ON` when the engine is the top-level project, `OFF` otherwise | warnings become errors |
| `OLY_SANITIZE` | `OFF` | builds with ASan and UBSan, dependencies included; ignored when the engine is not the top-level project |
| `OLY_SANITIZE_THREAD` | `OFF` | builds with TSan, dependencies included; ignored when the engine is not the top-level project; with `OLY_SANITIZE` it stops the configure |
| `OLY_BUILD_BENCH` | `OFF` | builds the benchmarks |
| `OLY_VEC_REPORT` | `OFF` | adds the compiler's vectorization report to the benchmarks |
| `OLY_INSTALL` | `OFF` | adds the install rules of the engine package, for the platform in `OLY_PACKAGE_PLATFORM`; needs `OLY_BUILD_NATIVE_HOST` |
| `OLY_BUILD_GAMES` | `OFF` | builds the engine's test games; needs `./spur ts` first, and `OLY_BUILD_NATIVE_HOST` on a native build |

## Native C++

```sh
./spur check ecs                  # build and run the tests of one module, without the slow ones
./spur check ecs queries          # one suite, slow or not (also contract_death)
PRESET=native-games ./spur check render2d   # a module that needs the native host
./spur clean                      # remove the two build volumes of this checkout
./spur test                       # configure, build and ctest in the debug-asan preset
./spur test -R '^ecs\.'           # one module
./spur test -R 'ecs.unit_world'   # one suite
./spur test -R 'contract_death'   # every death case
PRESET=release ./spur build       # tests and benchmarks in Release, asserts off
./spur dev ./build/debug-asan/tests/ecs_unit_world -tc="case name"   # one doctest TEST_CASE
./spur format <files>
./spur format-check
./spur format-check $(git ls-files '*.cpp' '*.hpp')   # from a git worktree
```

`check <module>` builds the target `oly_tests_<module>` and runs `^<module>\.` without the label `slow`; `check <module> <suite>` builds `<module>_<suite>` and runs `^<module>\.<suite>(\.|$)`, `slow` included. The label `slow` is on `ecs.fuzz_vs_model`, `physics2d.determinism` and `app.negative_compile.*` (`./spur check app negative_compile` runs those five). `./spur test` and CI run every test. A module or suite that does not exist fails: with no argument or more than two, `check` exits with 64, and ctest runs with `--no-tests=error`. `check` configures only a tree with no `build.ninja` or `Makefile`; after editing a preset, run `PRESET=dev ./spur configure`.

`check` does not show what a header of one module breaks in another: `./spur test` does.

The fuzz tests read the seed and the number of operations from `OLY_FUZZ_SEED` and `OLY_FUZZ_OPS`, and print the seed they used to stderr.

## ThreadSanitizer

```sh
./spur tsan-test                  # core, ecs, app and assets under TSan
./spur tsan-test -R '^core\.job_pool'
```

`tsan-test` adds `docker-compose.tsan.yaml` (`seccomp=unconfined` on `dev`) to `COMPOSE_FILE`, and runs the build and ctest under `setarch -R`. TSan aborts at start with `FATAL: ThreadSanitizer: unexpected memory mapping` on a kernel with `vm.mmap_rnd_bits=32`, such as Docker Desktop's VM, without `setarch -R`. No other task changes the sandbox.

## Native host and Windows

```sh
./spur native-games-test          # ctest in the native-games preset
./spur windows-test               # MinGW cross-build, every test under Wine (preset windows)
```

## WASM and TypeScript

```sh
./spur schema-tool                # oly-schema for the machine
./spur ts                         # the schemas and the TypeScript
./spur games-test                 # ts, then ctest in the wasm-games preset
PRESET=wasm-games-release ./spur games-test -R '^ts\.'
```

A `wasm-games*` configure runs `build/schema-tool/bin/oly-schema`, which `./spur ts` or `./spur schema-tool` builds.

## The engine as a subproject

```sh
./spur subproject-test            # native, then web
./spur subproject-test native     # in the dev container
./spur subproject-test web        # in the wasm container
```

`cmake/tests/consumer` fetches the engine with `FetchContent` from this checkout (`FETCHCONTENT_SOURCE_DIR_OLY`) and builds one game with `oly_add_game`. Each half fails unless the game prints `consumer ok`. The native half also fails when the consumer's own warning is missing from the build log (an engine subproject must not add `-Werror` to a game), when the configure fetched doctest, or when it registered engine tests. The web half fails when the link has no `-sALLOW_MEMORY_GROWTH=1`.

## The engine package

```sh
./spur engine-package linux-x64            # build/engine-package/oly-<version>-linux-x64.tar.gz
./spur engine-package-test linux-x64       # builds it, then the games
```

`engine-package` runs `tools/release/build_engine_package.sh`, which builds in `build/engine-package/<platform>/Debug` and `Release` and installs both into one prefix. It stops when git cannot read the commit of the checkout. The third platform, `windows-x64-ucrt`, needs MSYS2 UCRT64 on a Windows host and is built by `release.yml`.

`engine-package-test` runs `tools/release/tests/engine_package_run.sh`. It builds `cmake/tests/consumer` in Debug and Release and a game of the template from the checkout and against the package, and fails when a pair differs. On Linux it also builds the template game against an installed SDL3, static and shared (`tools/release/tests/system_sdl3_run.sh`), and moves one game between source, pinned and local mode with the real `oly`, in one build folder (`tools/release/tests/oly_modes_run.sh`). It checks the asserts of each configuration, a distribution, the components, and that no file of the package names a build folder.

## The game tasks and the consumer test

```sh
./spur oly-tools-test             # the shell tests of tools/oly/, in the wasm container
./spur consumer-test              # native, package, web, then docker
./spur consumer-test native       # in the dev container
./spur consumer-test web          # in the wasm container
./spur consumer-test docker       # on the host
./spur consumer-test package      # Linux in the dev container, then Windows under Wine in the windows container
```

`consumer-test` creates `consumer-game` with the checkout's launcher in `build/consumer/<environment>/`, with `OLY_ENGINE_DIR` set to the checkout ([local mode](../cli.md#local-mode)), then runs its `./oly test`.

- `web` packs `@oly/core` and `@oly/web-host` into `build/consumer/release/download/v<version>/` and serves them on `127.0.0.1:8765` through `OLY_RELEASE_URL`. It then checks that a pinned `oly sync` replaces the checkout's packages with the tarballs, and that a changed `package.json` rewrites the lock.
- `package` creates `packaged-game` in `build/consumer/package-<platform>/` and copies `tools/oly/tests/fixture/package_game/` over it: a game that loads `greeting.txt` through the default `assetRoot`, sets a development plugin's `Config` inside `#if OLY_DEV_PLUGINS`, and crashes as `OLY_TEST_CRASH=main|pool|abort` says, in `crashOnPurpose`. `tools/oly/tests/package_run.sh` runs `oly test` and `oly package` on it, extracts the zip into `/tmp/João jogo/` and runs it from `/`. It checks that the asset loads, that each crash mode leaves a log that `oly symbolize` turns into `crashOnPurpose` and `main.cpp:`, that a log of the first build stays readable after a second package and is refused once its symbols are deleted, and that a plugin in both lists, and a `PLUGINS` entry that needs a development plugin, stop the configure. On Linux it also runs the package as user 65534 beside a folder it cannot write, and the log must be in the data folder; on Windows it checks that no MinGW DLL is imported. Both run in `release.yml` as `engine` tasks.
- `docker` needs the games of `native` and `web`. It tags the local `oly-engine-*` images as `oly-local/oly-*:<version>`, runs `test --docker` in both games and `test --docker --platform windows` in the native one, then `test --host` of the native game, and checks that the host and Docker build folders are separate.

## The release tasks

No task publishes: the GitHub Actions workflow `release.yml` does, and it calls these tasks. The steps: [Cut a release](../../how-to/contributor/cut-a-release.md).

```sh
./spur release 0.2.0              # on the host: writes 0.2.0 into the tree and commits; no tag
./spur release-test               # the shell tests of tools/release
./spur stage 0.2.0                # on the host: writes build/release/0.2.0/
./spur stage-npm <folder>         # the npm pack of the two web packages
./spur staged-test 0.2.0          # web, native, then docker, against build/release/0.2.0
./spur staged-test 0.2.0 web
```

- `release <version>` writes the version into `project(Oly VERSION)`, `@oly/core`, `@oly/web-host` and `package-lock.json`, and commits `chore(release): <version>`; it prints `already on <version>` when nothing changed. It refuses a working tree with changes. A version that is not `MAJOR.MINOR.PATCH` exits with 64.
- `stage <version>` fails unless the tree carries `<version>` (`tools/release/check_version.sh`). `build/release/<version>/download/v<version>/` holds eight assets: the engine packages `oly-<version>-linux-x64.tar.gz` and `oly-<version>-windows-x64-msvcrt.tar.gz` (`release.yml` adds `oly-<version>-windows-x64-ucrt.tar.gz`), `oly-tools-<version>-linux-x64.tar.gz`, `oly-tools-<version>-windows-x64.tar.gz`, `oly-core-<version>.tgz`, `oly-web-host-<version>.tgz`, `oly` (the launcher stamped with the version) and `VERSION`. `latest/download/` holds copies of the last two.
- `staged-test <version>` serves `build/release/<version>` on `127.0.0.1:8766`, installs `latest/download/oly` on the `PATH`, creates a game with it with a fresh `OLY_HOME` under `build/staged/<environment>/`, and runs the game's `./oly doctor` and `./oly test`. It also creates one game with a launcher downloaded into the game's folder and one through the pipe. `OLY_ENGINE_DIR` is unset. `OLY_ENGINE_SOURCE_DIR` is this checkout for the web game and unset for the native one, which must build with the staged engine package. npm runs with an `@oly` registry of `http://127.0.0.1:9`, so a lookup of an `@oly` package in a registry fails the run. `docker` needs the games of `web` and `native`; it builds `oly-local/oly-<image>:<version>` from the local images, the staged linux-x64 `oly-tools` and the staged engine package at `/oly-package` in `dev` and `windows` (`tools/release/Dockerfile.tools`), runs `oly test --docker` in both games and `oly test --docker --platform windows` in the native one, and checks that the host, Docker and Windows build folders are separate.

## Benchmarks

The benchmark commands are in [Run the benchmarks](../../how-to/contributor/run-benchmarks.md).
