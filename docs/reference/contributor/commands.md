# Commands

[Reference](../../README.md#reference) · Concept: [Build, tests and tools](../../explanation/architecture/build-and-tests.md) · Setup: [Set up the toolchain](../../how-to/contributor/set-up-the-toolchain.md)

The `./spur` tasks of the engine repository, run from Git Bash at the repository root. Every task that builds or tests runs in a Docker container; the host needs only Git Bash and Docker.

## Run a task

- `./spur --list` shows the tasks, and `./spur --describe <task>` the help of one.
- Each task runs in the container its preset needs ([Services](#services)). Typed inside the wrong container, it exits with 64.
- `PRESET=<name>` chooses the preset of a task that takes one ([Presets](#presets)). The arguments after the task go to the tool the task runs (`ctest` for the test tasks).
- These host variables reach the container, and one unset on the host stays unset in it: `PRESET`, `OLY_FUZZ_SEED`, `OLY_FUZZ_OPS` and `CTEST_PARALLEL_LEVEL`. CI (`.github/workflows/ci.yml`) sets the last one, to run ctest in parallel.
- The compiler cache is on by default in the `dev`, `wasm` and `windows` containers: `CCACHE_DIR` is `/app/build/.ccache`, `CCACHE_MAXSIZE` is `500M` and `CMAKE_C_COMPILER_LAUNCHER` and `CMAKE_CXX_COMPILER_LAUNCHER` are `ccache`. A host variable of the same name replaces the default, and CI sets the same values to keep the cache between runs.
- Every build task runs at most 6 jobs. An unbounded `-j` used the 12 cores and 5.8 GiB of the 6.7 GiB of Docker Desktop in a `wasm-games` build (measured 2026-11-24).
- Images built before `./spur` existed lack `OLY_TOOLCHAIN` and stop with exit 69: run `./spur images`.
- `-x` and `-n` given on the host show only the dispatch to the container. To trace a task, run it inside: `./spur dev ./spur -x test`.

## Tasks

| Task | Runs in | What it does |
|---|---|---|
| `images` | host | builds the images from `toolchain.env`; the arguments go to `docker compose build` |
| `configure` | by preset | `cmake --preset $PRESET` (default `debug-asan`) |
| `build` | by preset | configures and builds `$PRESET` (default `debug-asan`) |
| `test` | by preset | builds and runs the tests of `$PRESET` (default `debug-asan`) |
| `native-games-test` | `dev` | the tests of a `native-games*` preset (default `native-games`): the native host and the desktop games |
| `windows-test` | `windows` | cross-compiles and runs the tests of a `windows*` preset (default `windows`) under Wine |
| `tsan-test` | `dev` | the tests of the `debug-tsan` preset under ThreadSanitizer; with no argument it runs `-R '^(core\|ecs\|app)\.'`, otherwise the arguments go to ctest |
| `dev` | `dev` | a command, or a shell, in the `dev` container |
| `wasm` | `wasm` | a command, or a shell, in the `wasm` container |
| `windows` | `windows` | a command, or a shell, in the `windows` container |
| `format` | `dev` | clang-formats the given files, or every tracked `.cpp` and `.hpp` with no argument; with no argument it fails when git cannot list the files (a git worktree), so pass them there |
| `format-check` | `dev` | fails when a given file, or a tracked `.cpp` or `.hpp`, is not formatted (CI runs it); with no argument it fails when git cannot list the files (a git worktree), so pass them there |
| `schema-tool` | `wasm` | builds `oly-schema` for the machine (preset `schema-tool`) |
| `ts` | `wasm` | builds `oly-schema`, configures `$PRESET` (default `wasm-games`), writes each test game's TS schema from its CMake target (`oly_typescript_schemas`) and the test-only schemas, and compiles the TS |
| `games-test` | `wasm` | `ts`, then the tests of a `wasm-games*` preset (default `wasm-games`) |
| `subproject-test` | `dev` and `wasm` | builds `cmake/tests/consumer`, a project outside the engine tree that fetches the engine with `FetchContent` |
| `oly-tools-test` | `wasm` | the shell tests of `tools/oly/` (launcher, `new`, build arguments, doctor, Docker dispatch, `npm pack`) |
| `consumer-test` | `dev`, `wasm`, host | creates a game from the template in local mode, then builds and tests it |
| `release-test` | `dev` | the shell tests of `tools/release/` |
| `release` | host | writes a version into the tree and commits it |
| `stage-npm` | `wasm` | `npm pack` of `@oly/core` and `@oly/web-host` into a folder |
| `stage` | host | builds the release assets of a version into `build/release/<version>` |
| `staged-test` | `dev`, `wasm`, host | installs, creates, builds and tests a game from the staged release |

`subproject-test`, `consumer-test` and `staged-test` each have one task per half, which the parent task runs: `subproject-native` and `subproject-web`, `consumer-native`, `consumer-web` and `consumer-docker`, `staged-native`, `staged-web` and `staged-docker`. Pass the half as the argument of the parent (`./spur consumer-test web`).

## Services

| Service | Image | Use |
|---|---|---|
| `dev` | `Dockerfile` (`gcc`, CMake, perf) | native build and tests |
| `perf` | `Dockerfile`, privileged | `perf stat` |
| `wasm` | `Dockerfile.wasm` (`emscripten/emsdk`, emsdk's Clang as the native compiler, node, Python) | WASM, TS, cost study |
| `windows` | `Dockerfile.windows` (`debian:trixie-slim`, mingw-w64 GCC, Wine) | Windows cross-build and tests under Wine |

A preset runs in the `wasm` service when its name starts with `wasm` or `native-clang`, or is `schema-tool`; in the `windows` service when it starts with `windows` or is `schema-tool-windows`; in `dev` otherwise.

## Presets

| Preset | What for |
|---|---|
| `debug-asan` (default) | tests with ASan + UBSan and asserts enabled |
| `debug-tsan` | tests with ThreadSanitizer and asserts enabled; `./spur tsan-test` |
| `release` | tests and benchmarks with `OLY_ENABLE_ASSERTS=0` |
| `relwithdebinfo` | benchmarks for `perf` |
| `schema-tool` | `oly-schema` built for the machine in the `wasm` image (Release, no tests, target `oly-schema` only); `./spur schema-tool` |
| `schema-tool-linux`, `schema-tool-windows` | the `oly-schema` of a release: linux-x64 (static) and windows-x64 (MinGW, static); `./spur stage` builds both |
| `native-clang`, `native-clang-32`, `native-clang-32-scalar`, `native-clang-avx2`, `wasm-scalar`, `wasm-simd` | ladder of the native × WASM cost study |
| `wasm-debug` | ECS tests in WASM |
| `wasm-games`, `wasm-games-release` | the engine's test games, `capi`, TS tests |
| `native-games` (from `debug-asan`), `native-games-release` (from `release`, no tests) | the native host on Linux |
| `windows`, `windows-release` | the same, cross-compiled with `cmake/toolchains/mingw-w64.cmake` |

Build directories are `build/<preset>/`. Test executables are `build/<preset>/tests/<module>_<suite>` and benchmark executables `build/<preset>/bench/ecs_bench_*`.

## Engine options

The presets set these CMake options. The options a game sets (`OLY_BUILD_NATIVE_HOST`, `OLY_BUILD_TESTS`, `OLY_ENABLE_ASSERTS`) are in [CMake](../cmake.md#options).

| Option | Default | What it does |
|---|---|---|
| `OLY_WERROR` | `ON` when the engine is the top-level project, otherwise `OFF` | warnings become errors |
| `OLY_SANITIZE` | `OFF` | builds with ASan and UBSan, dependencies included. Ignored when the engine is not the top-level project |
| `OLY_SANITIZE_THREAD` | `OFF` | builds with TSan, dependencies included. Ignored when the engine is not the top-level project; with `OLY_SANITIZE` it stops the configure, because the two sanitizers exclude each other |
| `OLY_BUILD_BENCH` | `OFF` | builds the benchmarks |
| `OLY_VEC_REPORT` | `OFF` | adds the compiler's vectorization report to the benchmarks |
| `OLY_BUILD_GAMES` | `OFF` | builds the engine's test games; run `./spur ts` first. On a native build it also needs `OLY_BUILD_NATIVE_HOST` |

## Native C++

```sh
./spur test                       # configure + build + ctest in the debug-asan preset (ASan+UBSan, asserts enabled)
./spur test -R '^ecs\.'           # one module (the arguments go to ctest)
./spur test -R 'ecs.unit_world'   # one suite
./spur test -R 'contract_death'   # all death cases
PRESET=release ./spur build       # builds tests + benchmarks in Release, asserts disabled
./spur dev ./build/debug-asan/tests/ecs_unit_world -tc="case name"   # one specific doctest TEST_CASE
./spur format <files>             # clang-format the given files; with no argument, every tracked .cpp/.hpp
./spur format-check               # fails when a tracked .cpp/.hpp is not formatted
./spur format-check $(git ls-files '*.cpp' '*.hpp')   # from a git worktree, git fails in the container: pass the files
```

The fuzz tests (`fuzz_vs_model`, parts of `command_buffer`) read the seed and the number of operations from `OLY_FUZZ_SEED` and `OLY_FUZZ_OPS` (`engine/runtime/ecs/tests/support/model.hpp`). The seed used is printed to stderr, to reproduce a failure.

## ThreadSanitizer

```sh
./spur tsan-test                  # core, ecs and app under TSan
./spur tsan-test -R '^core\.job_pool'
```

TSan aborts at start (`FATAL: ThreadSanitizer: unexpected memory mapping`) when the kernel randomizes mappings with `vm.mmap_rnd_bits=32`, which Docker Desktop's VM does, and `setarch -R` is the fix. Docker's default seccomp profile refuses the call it makes, so `tsan-test` layers `docker-compose.tsan.yaml` (`seccomp=unconfined` on `dev`) over `COMPOSE_FILE` and runs the build and ctest under `setarch -R`. Only this task loosens the sandbox.

## Native host and Windows

```sh
./spur native-games-test                   # ctest in the native-games preset: native_host.* and everything else
./spur windows-test                        # cross-compiles with MinGW and runs every test under Wine (preset windows)
```

`native-games-test` accepts only `native-games*` presets, and `windows-test` only `windows*` ones; otherwise they exit with 64. The arguments go to ctest. The first configure of a `native-games*` or `windows*` preset fetches SDL3.

## WASM and TypeScript

```sh
./spur schema-tool        # builds oly-schema for the machine (preset schema-tool)
./spur ts                 # generates the schemas and compiles the TS
./spur games-test         # ts + ctest in the wasm-games preset (ECS in WASM, capi, TS tests)
PRESET=wasm-games-release ./spur games-test -R '^ts\.'   # Release: only the TS validations catch the errors
```

- The `wasm-games*` presets require `./spur ts` (or `./spur schema-tool`) before configuring: `oly_add_game` runs `build/schema-tool/bin/oly-schema`.
- `./spur games-test` and `./spur ts` accept only `wasm-games*` presets and exit with 64 for another one. Without `PRESET`, they use `wasm-games`.
- To run a TS benchmark, see [Run the benchmarks](../../how-to/contributor/run-benchmarks.md).

## The engine as a subproject

```sh
./spur subproject-test          # builds cmake/tests/consumer native, then web, and runs both
./spur subproject-test native   # only the native one, in the dev container
./spur subproject-test web      # only the web one, in the wasm container
```

`cmake/tests/consumer` fetches the engine with `FetchContent`, here from this checkout through `FETCHCONTENT_SOURCE_DIR_OLY`, and builds one game with `oly_add_game`. Each run must print `consumer ok`.

## The game tasks and the consumer test

```sh
./spur oly-tools-test             # the shell tests of tools/oly/, in the wasm container
./spur consumer-test              # native, web, then docker
./spur consumer-test native       # in the dev container
./spur consumer-test web          # in the wasm container
./spur consumer-test docker       # on the host
```

`consumer-test` creates a game through the launcher (`sh tools/oly/oly new consumer-game --version <version>`) in `build/consumer/<environment>/`, with `OLY_ENGINE_DIR` set to this checkout (local mode), then builds and tests it as a user of `oly` would. The release pipeline does not run it: it tests the staged release, the files it publishes, with `staged-test`; run `consumer-test` when a change touches local mode.

- `web` first packs `@oly/core` and `@oly/web-host` into `build/consumer/release/download/v<version>/` and serves them on `127.0.0.1:8765`, which the game installs from through `OLY_RELEASE_URL`. It then checks that going back to the pinned version replaces the checkout's packages in `node_modules`.
- `docker` needs the games the two earlier runs left. It tags the local `oly-engine-*` images as `oly-local/oly-*:<version>` and runs `test --docker` in both games, `test --docker --platform windows` in the native one (MinGW and Wine), and `test --host` of the native game again, so the host and Docker build directories are shown to live side by side.

To run a game task from a checkout, enter through the launcher with `OLY_ENGINE_DIR` set ([Build with an engine checkout](../../how-to/build-with-an-engine-checkout.md)). The launcher makes a relative `OLY_ENGINE_DIR` absolute first.

## The release tasks

Nothing here publishes anything: the GitHub Actions workflow `release.yml` does that, and only after the same checks have passed on Linux and on Windows. `release.yml` calls these tasks. The steps are in [Cut a release](../../how-to/contributor/cut-a-release.md).

```sh
./spur release 0.2.0                  # on the host: writes 0.2.0 into project(Oly VERSION), @oly/core, @oly/web-host and package-lock.json, and commits; no tag
./spur release-test                   # the shell tests of tools/release (version scripts, and the archive checks, which need ./spur stage of the version in CMakeLists.txt first)
./spur stage 0.1.0                    # on the host: builds both oly-schema, packs the npm tarballs and writes build/release/0.1.0/
./spur stage-npm <folder>             # only the npm pack of the two web packages
./spur staged-test 0.1.0              # web, native, then docker, against build/release/0.1.0
./spur staged-test 0.1.0 web          # in the wasm container; native: in the dev container; docker: on the host
```

- `./spur release` refuses a working tree with changes. A version that is not `MAJOR.MINOR.PATCH` exits with 64. If npm or the check fails after the files were rewritten, `git checkout .` drops the changes.
- `./spur stage <version>` fails unless the tree already carries `<version>` (`tools/release/check_version.sh`). `build/release/<version>/` has GitHub's layout: `download/v<version>/` holds `oly-tools-<version>-linux-x64.tar.gz`, `oly-tools-<version>-windows-x64.tar.gz`, `oly-core-<version>.tgz`, `oly-web-host-<version>.tgz`, `oly` (the launcher stamped with the version) and `VERSION`: six assets. `latest/download/` holds copies of the last two, which is what GitHub serves from the assets of the latest release.
- `staged-test` is the consumer test against the staged tree, not the checkout: it serves `build/release/<version>` on `127.0.0.1:8766`, creates a game through the pipe that reads `latest/download/oly` with a fresh `OLY_HOME` under `build/staged/<environment>/`, then runs the game's own `./oly`: `doctor` and `test`. `OLY_ENGINE_DIR` stays unset, so the tools are the downloaded ones; `OLY_ENGINE_SOURCE_DIR` is this checkout, as the tag does not exist yet. `npm` runs with a user config whose `@oly` registry is `http://127.0.0.1:9`, so a lookup of an `@oly` package in the registry fails the run. `docker` needs the two games `web` and `native` left; it builds `oly-local/oly-<image>:<version>` from the local `oly-engine-*` images plus the staged linux-x64 `oly-tools` (`tools/release/Dockerfile.tools`), runs `oly test --docker` in both and `oly test --docker --platform windows` in the native one, and checks that the native game kept its host, Docker and Windows build directories apart.

## Benchmarks

The benchmark commands are in [Run the benchmarks](../../how-to/contributor/run-benchmarks.md).
