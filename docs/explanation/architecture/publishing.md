# Publishing

[Docs](../../README.md#explanation) · [Oly architecture](README.md)

Code in `tools/oly/`, `tools/release/`, `templates/game/`, `cmake/OlyToolchain.cmake` and `.github/workflows/release.yml`. Specs: `docs/superpowers/specs/2026-11-17-publishing-design.md` and `2026-11-23-repo-local-launcher-design.md`.

How a game outside this repository gets the engine: a versioned release, the `oly` launcher that fetches it, local mode for engine work, and the file that fixes the toolchain. The commands are in [The `oly` command](../../reference/cli.md) and in [Commands](../../reference/contributor/commands.md); the steps of a release are in [Cut a release](../../how-to/contributor/cut-a-release.md). This page says why they are shaped this way. Releases serve indie 2D games made outside this repository.

```
engine repository                          a game's repository
──────────────────                         ──────────────────────────────
tag v0.1.0 (the C++ source)                oly.env        OLY_VERSION=0.1.0
GitHub Release v0.1.0                      CMakeLists.txt the engine package, or FetchContent at v0.1.0
  oly-0.1.0-<platform>.tar.gz         ◄──                 the engine compiled, for a desktop game
  oly-tools-0.1.0-<platform>.tar.gz   ◄──  oly           the launcher, committed; downloads and runs it
  oly-core-0.1.0.tgz, oly-web-host-…       package.json   the two tarballs
  oly, VERSION
ghcr.io/esliph/oly-{dev,wasm,windows}:0.1.0 ◄── --docker
```

## Versioning

- One version for the whole release, in semver: the C++ package, `@oly/core`, `@oly/web-host` and the images carry it. While it is `0.x`, a minor release may break compatibility.
- The version is written in several places that must agree: `project(Oly VERSION)` in `CMakeLists.txt`, the `package.json` files of the root, `@oly/core` and `@oly/web-host`, the web host dependency on core and `package-lock.json`. `./spur release <version>` rewrites them (and `package-lock.json`) and commits. It creates no tag.
- Releases are cut from `master`.

## The tag comes last

The tag **is** the C++ source: `FetchContent` fetches the engine at `v<version>`, and no other file holds that source. It is no longer the only way a game gets the engine: a desktop game takes it compiled, from the release ([The engine as a package](#the-engine-as-a-package)). A tag pushed before the checks would be a published version that did not pass them, so the pipeline (`.github/workflows/release.yml`, started by hand with the version as input) creates the tag only at the end, on the commit it tested.

The pipeline builds the release once and promotes it: the jobs after `build` test the files `build` made, never a rebuild of them, and `publish` pushes the very images and assets they tested.

| Job | What it does |
|---|---|
| `check` | the dispatch is on `master`; the input version equals the versions of the tree (`project(Oly VERSION)`, the root and the two web `package.json`, their dependency and the lock file entries); the tag does not exist |
| `build` | builds the three images from `toolchain.env`; stages the release; tests the release scripts and archives; saves the images and the staged tree |
| `engine` | one job per task, in parallel, each in the saved image it needs: `test`, `games-test`, `native-games-test`, `windows-test`, `subproject-test`, `consumer-package`, and `engine-package-test` for each of the two platforms Docker builds |
| `staged-linux` | runs the staged consumer test (`web`, `native`, `docker`) with the saved images, and saves the images it built over them for `publish` |
| `windows` | builds and tests the `windows-x64-ucrt` engine package, then runs the staged consumer test on `windows-latest`, with Git Bash, MSYS2 UCRT64, Ninja and emsdk |
| `publish` | only without `dry_run`, and only if the others passed: loads the saved images and checks they are the tested ones, pushes them, tags the commit and creates the release |

`dry_run` is on by default: everything runs and nothing is published. A dry run may start from any branch, and an existing tag is then only a warning, so a change to the pipeline can run before it reaches `master`. One release runs at a time. A failed `publish` is re-run as "Re-run failed jobs": the tag and the release are created only when missing.

The repository is public, so a game downloads every asset without a token. The first push of each image creates a GHCR package that is private until its visibility is set to public.

## The release

| Asset | Content |
|---|---|
| `oly-tools-<version>-linux-x64.tar.gz`, `oly-tools-<version>-windows-x64.tar.gz` | the tools of one platform ([below](#oly-tools)) |
| `oly-<version>-linux-x64.tar.gz`, `oly-<version>-windows-x64-msvcrt.tar.gz`, `oly-<version>-windows-x64-ucrt.tar.gz` | the engine compiled in Debug and Release ([below](#the-engine-as-a-package)) |
| `oly-core-<version>.tgz`, `oly-web-host-<version>.tgz` | `npm pack` of the two web packages; a game's `package.json` names their URLs |
| `oly` | the launcher, stamped with the version; the pipe that creates a game and the launcher read it |
| `VERSION` | the version as text, which `latest/download/VERSION` serves for "the latest release" |

The images are `ghcr.io/esliph/oly-dev`, `oly-wasm` and `oly-windows`, tagged with the version. Each one has the linux-x64 `oly-tools` of its release baked at `/oly-tools`, and `oly-dev` and `oly-windows` have the engine package of their compiler at `/oly-package` (`tools/release/Dockerfile.tools`).

### `oly-tools`

One archive per platform. Its root is the contract between the launcher and a version:

```
spur                 the runner, pinned per engine version
oly                  the launcher of this version, which oly new and oly upgrade copy
Spurfile             the game tasks: new, build, test, run, clean, sync, doctor
toolchain.env        the toolchain versions of this release
bin/oly-schema       prebuilt for the platform (.exe on Windows)
template/            common/, web/, native/: what oly new copies
cmake/mingw-w64.cmake  the toolchain file of the Windows cross-build
docker-compose.yaml  the services of --docker
```

`oly-schema` ships prebuilt. It is a host tool with no ABI link to the game, and shipping it means a web game on Windows needs no native C++ compiler to generate the schema. The Linux one links statically: a dynamic one needs the glibc of the image it was built in, and the `wasm` image has an older one. The Windows one is a static MinGW build. `cmake/mingw-w64.cmake` is in the archive because a game on Linux that builds the `.exe` has no engine checkout to take it from.

The archives are built in the `dev` container, because Git Bash on Windows cannot give `bin/oly-schema` the executable bit.

## The launcher

`oly` is a POSIX sh script, like `spur`. It knows only how to find and fetch a version: everything else belongs to the `Spurfile` of that version, so the launcher rarely changes and every engine version brings its own tasks.

```
~/.oly/
  versions/0.1.0/      an extracted oly-tools archive
    package/linux-x64/ an extracted engine package, downloaded by the first desktop build
```

A game holds its own copy as `./oly`: `oly new` copies the launcher of the version from `oly-tools`, and `oly upgrade` replaces it. A game is created by piping `latest/download/oly` into `sh`, so nothing is installed on the machine and nothing touches the `PATH`.

A launcher may also be installed outside a game, on the `PATH`. Inside a game that has a `./oly`, it runs that file with the same arguments, so one command gives one result whichever launcher starts it. Three reasons keep the hand-over off:

- `self-update`, `new`, `--version` and `upgrade` are about the running file or about the game's launcher itself. `upgrade` in particular must repair a `./oly` that is broken or too old to know the command.
- In local mode the checkout's launcher is the one being developed.
- A game without `./oly` runs the version it pins, as before.

The launcher tells whether it is the game's `./oly` by the folder and the name of `$0`, without following a link at `$0`: a `./oly` that links to a global `oly` would otherwise hand over to itself forever.

Its contract with a version, for a command inside a game:

1. Walk up from the current folder to `oly.env` and read `OLY_VERSION`. Outside a game only `new`, `self-update`, `--version` and `doctor` run.
2. If `~/.oly/versions/<version>/spur` is missing, download `oly-tools-<version>-<platform>.tar.gz` from `$OLY_RELEASE_URL/download/v<version>/` and extract it. The archive is extracted beside its final folder and moved in whole, so an interrupted run never leaves a half-filled version that the next run trusts.
3. Run `sh <version>/spur -f <version>/Spurfile -C <game root> <task> [arguments]` with `OLY_GAME_DIR`, `OLY_TOOLS_DIR` and `OLY_VERSION` in the environment.

The launcher keeps only four commands that cannot live in a version. `new` needs a version before there is a game, `upgrade` changes which version the game uses and replaces the launcher, `self-update` replaces the running launcher, and `--version` must answer when no tools are installed. `new` and `doctor` outside a game use the latest release, which the launcher reads from `latest/download/VERSION`; in local mode they use the version of `project(Oly VERSION)` in the checkout.

`OLY_RELEASE_URL` (default `https://github.com/esliph/oly/releases`) is the base of every download. A folder served over HTTP, or over `file://`, with GitHub's layout (`download/v<version>/...` and `latest/download/...`) works as a release. This is what lets the staged tests run before anything exists on GitHub.

## Local mode

`OLY_ENGINE_DIR=<checkout>` replaces every part of a version with the checkout, so a change in the engine shows in a game without a release. What each part is in a pinned version and in local mode is in [The `oly` command](../../reference/cli.md); this section says only why it works that way. The C++ engine comes from the checkout through `-DFETCHCONTENT_SOURCE_DIR_OLY=<checkout>`.

`FETCHCONTENT_SOURCE_DIR_OLY` and `oly_DIR`, the folder of the engine package, are passed on every configure, empty when they do not apply: a value left in the CMake cache by an earlier run would otherwise keep building the checkout, or keep linking the package. `node_modules/.oly-install` records the platform and the mode of the last install (`linux-x64 pinned`, `windows-x64 local`). When either changes, `node_modules` is removed and installed again: esbuild ships a binary per platform, and a checkout's packages must not outlive local mode.

A change to an engine Dockerfile reaches a game only with the next release, since local mode uses the published image.

## `toolchain.env`

One file at the engine root holds the toolchain versions: `EMSDK_VERSION`, `GCC_VERSION`, `GCC_MINIMUM`, `MINGW_GCC_MINIMUM`, `CMAKE_VERSION`, `CMAKE_MINIMUM`, `NINJA_MINIMUM` and `GLIBC_PACKAGE_MINIMUM`. A version is written there and nowhere else. Three readers:

| Reader | Use |
|---|---|
| `./spur images` and the Dockerfiles | the versions are build arguments, with no default |
| `oly doctor`, from the copy in `oly-tools` | one line per tool, `ok`, `old`, `untested`, `missing` or `wrong` |
| the configure of a game (`cmake/OlyToolchain.cmake`) | stops the build with a message that names both versions |

**Emscripten** must equal `EMSDK_VERSION`: the engine is tested with that one version, and Emscripten changes link flags and run-time behaviour between versions. `-DOLY_ALLOW_UNTESTED_TOOLCHAIN=ON` turns the error into a warning. **GCC, MinGW GCC, CMake and Ninja** have a minimum, since the game's own compiler builds the engine. The minimums are the versions the images test with, not bisected: an older toolchain is untested, not known to fail. `Dockerfile.windows` fails its build if Debian's MinGW is below the minimum.

The `wasm` image builds `oly-schema` with emsdk's Clang (`CC=clang`), because the image's default GCC is below `GCC_MINIMUM`.

## When Docker is used

| Where | Docker |
|---|---|
| Developing the engine | always, through `./spur` |
| The release pipeline | builds the images, tests in them, publishes them |
| A game, default | not used: host tools, checked against `toolchain.env` |
| A game, `--docker` or `OLY_RUNNER=docker` | the same task in the image of the pinned version, the game mounted at `/game` |
| A game's CI | `oly test --docker`, so the runner installs no toolchain |

With `--docker` the launcher's `Spurfile` runs again inside the container with `--host`, from `/oly-tools` (or `/oly` in local mode). Each runner has its own build directory (`build/cmake`, `build/cmake-docker`, with `-windows` for the cross-build), because one CMake cache cannot serve a container path and a host path.

```mermaid
flowchart TD
  oly["./oly TASK, in the game folder"] --> tools["the oly-tools Spurfile:<br/>the pinned OLY_VERSION in OLY_HOME,<br/>or tools/oly of OLY_ENGINE_DIR in local mode"]
  tools --> runner{"--docker, or<br/>OLY_RUNNER=docker?"}
  runner -- no --> host["host tools,<br/>checked against toolchain.env"]
  runner -- yes --> service{"service"}
  service -- "web game" --> wasm["oly-wasm:OLY_VERSION"]
  service -- "native game" --> dev["oly-dev:OLY_VERSION"]
  service -- "native game, --platform windows" --> windows["oly-windows:OLY_VERSION"]
  wasm & dev & windows --> inside["the same task with --host,<br/>game at /game, oly-tools at /oly-tools<br/>or the checkout at /oly"]
  host --> hostBuild["build/cmake<br/>build/cmake-windows"]
  inside --> dockerBuild["build/cmake-docker<br/>build/cmake-windows-docker"]
  hostBuild & dockerBuild --> task{"task"}
  task -- test --> ctest["ctest --test-dir"]
  task -- "run, native" --> exe["games/GAME, or GAME.exe;<br/>on the host only: no window opens in the container"]
  task -- "run, web" --> serve["esbuild serves build/web<br/>on 0.0.0.0:8000"]
```

## Game builds are `Debug`

`oly build`, `oly test` and `oly run` configure with `CMAKE_BUILD_TYPE=Debug`, so `OLY_ASSERT` stops a contract violation in a game. Debug stays the default. `--release` configures `Release` in its own directory (`build/cmake-release`), for measuring: it is the same game with no asserts and no packaging. The engine's release presets are for measuring, not for the game's everyday loop.

Shipping has its own build, `oly package`: `Release` with debug information, in `build/cmake-distribution`, configured with `OLY_DISTRIBUTION=ON`. The build does three things that `--release` does not: the game's `DEV_PLUGINS` leave the build, the executable is stripped and its debug information goes to a symbols folder named by the build id, and the host behaves as a player's game (assets beside the executable, no hot reload, a crash log, no console on Windows). The first two are rules of the game's CMake. The third is data that the game's build gives the host through `oly::app::buildInfo()`, so the engine's libraries are the same in every `Release` build.

### How a distribution differs from a measurement build

| | `oly build --release` | `oly package` |
|---|---|---|
| Directory | `build/cmake-release` | `build/cmake-distribution` |
| Development plugins | in the game | out of the game |
| Debug information | none | in the symbols folder, not in the executable |
| `assetRoot` | the working folder | the executable's folder |
| Crash log | none | yes |
| World hash of a scenario | the same | the same |

## The engine as a package

A desktop game changes its own code many times a day and the engine almost never, so compiling the engine in each game is wasted work. `oly-<version>-<platform>.tar.gz` is a CMake package: `find_package(Oly)` gives the same `oly::` targets and the same functions as the source does. One `FetchContent_Declare` with `FIND_PACKAGE_ARGS` covers both ways, so a game does not know which one it got.

- **Debug and Release.** Debug is the everyday build, and its contracts are checked inside compiled functions, so the package needs Debug libraries as much as Release ones. Release is compiled with `-g`: a packaged game gets file and line inside the engine, and `-g` does not change the generated code.
- **One package per C runtime on Windows.** A static library compiled for MSVCRT does not link into a UCRT program. Docker builds the first with Debian's MinGW; the second needs MSYS2 on a Windows host, so the job `windows` builds it.
- **It refuses itself.** A C++ library fits a compiler, a standard library and a C library, and a wrong pair fails late, at link time or in a player's machine. `OlyPackageCheck.cmake` reads what the compiler predefines and says the reason at configure time; `FetchContent` then compiles the source. The web has no package: its flags change the whole program.
- **SDL3 is inside.** The game gets the version the engine was tested with. A game that needs its own compiles the engine from source with `OLY_USE_SYSTEM_SDL3`; two SDL3s in one program would be two window systems.
- **The functions a game calls are the same files.** `oly_add_game` finds the engine's own files (the schema of `app`, the licenses, `toolchain.env`) by a key (`OlyEngineFiles.cmake`), which the source configure points at the checkout and the package at its prefix. `OlyPlugins.cmake`, written at install time, fills the plugin registry that the source configure fills.

`./spur engine-package-test` builds the same games both ways and compares them, and `games/enxame/tests/engine_package_gate.sh` compares the world hashes of a whole game ([Enxame baselines](../../reference/benchmarks/enxame/README.md#phase-7c-the-prebuilt-engine)).

## The engine as a subproject

A web game, local mode and a desktop game with no package that fits compile the engine with `FetchContent`; `oly_add_game` and the `oly::` targets come with it. When the engine is not the top-level project:

- `OLY_BUILD_TESTS`, `OLY_BUILD_BENCH` and `OLY_BUILD_GAMES` are off, the boundary lint is not registered and `OLY_SANITIZE` adds no global flags;
- `OLY_WERROR` is off: `oly_warnings` still applies `-Wall -Wextra -Wpedantic` and `-ffp-contract=off` to the game target, and the game turns `-Werror` on if it wants;
- `OLY_SCHEMA_TOOL` is an input: for a web game `oly` passes the prebuilt `oly-schema` of the version, or the one it built from the checkout. A desktop game that compiles the engine builds `oly-schema` with itself;
- `OLY_ENVIRONMENT` is derived where the game sees it, and a native game needs `OLY_BUILD_NATIVE_HOST`, which the game tasks turn on;
- nothing a game calls uses a path relative to the engine root.

`CMakePresets.json` stays container-only. The game tasks pass the configure options directly, with the Emscripten toolchain file found through `$EMSDK`.

## The consumer test

The consumer test creates a game with `oly new`, for `web` and for `native`, builds it and runs its test: a node smoke test against the real WASM for the web game, a headless run (`--frames`, `SDL_VIDEO_DRIVER=dummy`) for the native one. The staged runs create a game in the three ways a user has: an `oly` installed on the `PATH`, an `oly` downloaded into the game's folder, and the pipe into `sh`. It runs in three ways:

| Run | Where | What it proves |
|---|---|---|
| Local mode | `./spur consumer-test`, by hand | the template, the game tasks and the subproject build work from the checkout, and `sync` moves a game between local mode and its pinned version |
| Staged, Linux | `./spur staged-test <version>`; the `staged-linux` job | the files just built work as a game downloads them: launcher, `oly-tools` layout, prebuilt `oly-schema`, npm tarballs, the images with `--docker` and `--platform windows` |
| Staged, Windows | the `windows` job | the same on the user's platform: Git Bash path conversion, host MinGW, emsdk on Windows, the `.exe` `oly-schema` |

The pipeline runs only the staged ones. The staged tree is packed from the same checkout, so the template and the game tasks it runs are the checkout's: running them again in local mode would build the same games a second time and prove nothing more about the files the pipeline publishes. Local mode stays a task for changes to local mode itself.

A staged release is the release files written to a folder with GitHub's layout (`./spur stage <version>`). `OLY_RELEASE_URL` points the launcher at it, and a native game downloads the staged engine package. A web game compiles the commit being released (`OLY_ENGINE_SOURCE_DIR`, passed as `FETCHCONTENT_SOURCE_DIR_OLY`), because the tag does not exist yet. The staged run sets the npm `@oly` registry to an address that refuses connections, so a game that tried to fetch an `@oly` package from the registry would fail.

## Limits

`FetchContent` at a real tag is the one step the tests do not run before publishing: games exercise it after the release exists. The rest is in [Known limitations](../../reference/limits.md).

See also: [Build, tests and tools](build-and-tests.md), [Repository map](../../reference/contributor/repository.md), [Main architectural decisions](decisions.md).
