# The `oly` command

[Reference](../README.md#reference) · Why: [Environments and hosts](../explanation/environments-and-hosts.md)

`oly` creates a game in its own repository, builds it, tests it and runs it. A game pins one engine version in `oly.env`, and `oly` downloads the tools of that version on first use. The messages of `oly` are in [Errors](errors.md#oly).

## Host requirements

The versions are in [`toolchain.env`](../../toolchain.env).

| | Linux | Windows |
|---|---|---|
| Shell | a POSIX shell | Git Bash. `oly` is a POSIX shell script; PowerShell and `cmd` do not run it |
| `oly` itself | `curl`, `tar` | `curl`, `tar` (Git Bash has both) |
| Desktop game | `cmake`, `git`, `make`, GCC `GCC_MINIMUM` or newer; to compile the engine from source, the X11 and Wayland development headers that SDL3 needs (listed in the engine's `Dockerfile`); Wine for the tests of a `--platform windows` build | MSYS2 UCRT64 with `mingw-w64-ucrt-x86_64-gcc`, `mingw-w64-ucrt-x86_64-cmake` and `mingw-w64-ucrt-x86_64-ninja`, its `bin` folder on the `PATH` of Git Bash |
| Web game | `cmake`, `git`, `make`, GCC, Node.js with npm, emsdk `EMSDK_VERSION` with `emsdk_env.sh` sourced | the three MSYS2 packages above, Node.js with npm, emsdk `EMSDK_VERSION` with `emsdk_env.sh` sourced |
| `--docker` | Docker with the compose plugin; a web game also needs Node.js with npm on the host | the same |

`oly` runs on Linux and on Windows in Git Bash only: another system stops with `unsupported host`. MSVC and macOS are not supported ([Limits](limits.md)).

## The launcher

The launcher is the script `oly`. `oly new` copies it into the game as `./oly`, mode 755. The launcher of the latest release is served at `https://github.com/esliph/oly/releases/latest/download/oly`.

To create a game, install the launcher once, in a folder on the `PATH` (`~/.local/bin` on Linux, `~/bin` on Git Bash):

```sh
mkdir -p ~/.local/bin
curl -fsSL https://github.com/esliph/oly/releases/latest/download/oly -o ~/.local/bin/oly && chmod +x ~/.local/bin/oly
oly new <game> --environment native
```

Or, with nothing installed, download it into the folder of the game:

```sh
mkdir <game> && cd <game>
curl -fsSLO https://github.com/esliph/oly/releases/latest/download/oly
sh oly new . --environment native
```

To uninstall, delete the file; the downloaded versions stay in `$OLY_HOME`. [`oly self-update`](#oly-self-update) updates an installed launcher. Piping the launcher into `sh` also works, with nothing left on the machine but the game:

```sh
curl -fsSL https://github.com/esliph/oly/releases/latest/download/oly | sh -s -- new <game> --environment native
```

A failed download creates nothing, and the pipe still exits 0. No command changes the `PATH` or a shell profile.

Git on Windows records `./oly` without the executable bit. `sh ./oly` runs it without the bit; `git update-index --chmod=+x oly` records the bit.

Inside a game, the launcher finds the game by walking up from the current folder to the nearest `oly.env`. It reads `OLY_VERSION` there, downloads `oly-tools-<version>-<platform>.tar.gz` into `$OLY_HOME/versions/<version>/` when that folder has no tools yet, and runs the task of that version. Outside a game, only `new`, `self-update`, `doctor` and `--version` run; every other command stops with `not inside an Oly game`.

Inside a game, a launcher that is not the game's `./oly` hands the command over to it, so `oly` and `./oly` give the same result. It does not hand over:

| Case | What runs instead | Why |
|---|---|---|
| `self-update` | the launcher that is running | the command is about that file |
| `new` | the launcher that is running | the command does not act on the current game |
| `--version` | the launcher that is running | it answers which launcher runs |
| `upgrade` | the launcher that is running | it repairs a broken `./oly`, and an older `./oly` needs a version |
| local mode | the launcher that is running, with the checkout | the launcher of the checkout is the one under development |
| the game has no `./oly` | the version the game pins | a game without `./oly` still works |

`oly` with no command lists the commands. An unknown command stops with `unknown task: <command>` and exit code 67. Every other wrong use exits with 64, and a failure with 1.

## Commands

| Command | What it does |
|---|---|
| `oly new <directory> --environment web\|native [--name <name>] [--version <version>]` | creates a game in `<directory>` from the template of the engine release ([`oly new`](#oly-new)) |
| `oly doctor [--environment web\|native] [--docker\|--host]` | checks the host tools against `toolchain.env`; exits 1 when a line is not `ok` |
| `oly build [options]` | builds the game |
| `oly test [options]` | builds the game, then runs `ctest --output-on-failure --no-tests=error` in its build folder |
| `oly run [options] [arguments]` | builds the game and runs it |
| `oly package [options]` | desktop game only: writes the folder, the `.zip` and the symbols of a distribution to `dist/` ([`oly package`](#oly-package)) |
| `oly symbolize <crash.log> [--symbols <folder>] [--docker\|--host]` | prints a crash log with the function, file and line of each frame of the game ([`oly symbolize`](#oly-symbolize)) |
| `oly clean` | removes `build/` |
| `oly sync` | installs the npm packages of a web game, as `package.json` and the mode ask ([Local mode](#local-mode)); `oly build` runs it |
| `oly platform` | prints the host platform: `linux-x64` or `windows-x64` |
| `oly upgrade [<version>]` | moves the game to another engine release ([`oly upgrade`](#oly-upgrade)) |
| `oly self-update` | replaces the launcher that is running with the one of the latest release ([`oly self-update`](#oly-self-update)) |
| `oly --version` | prints `oly <launcher version>` and, inside a game, `engine <version> (oly.env)` or, in local mode, `engine <checkout> (local)` |

### `oly new`

`<directory>` is a name, `.`, or a relative or absolute path. A relative path starts at the folder where `oly` runs. Missing parent folders are created. A path, `.` and `--name` need version `0.3.0` or newer: with `--version 0.2.0`, the `oly new` of that release takes a name only.

The game's name is `--name`, or else the last part of the directory's absolute path. It matches `[a-z][a-z0-9-]*` and is not `test`, `all`, `clean`, `help`, `install`, `package`, `oly` or `oly-*`.

A directory that exists is accepted when nothing `oly new` writes is already there. Otherwise it lists every conflict, exits with 64 and writes nothing. In a web game, `package-lock.json` and `node_modules` also count, since `npm install` writes them. A file `oly` that is a launcher (a regular file whose last line is `# end of oly`) is not a conflict: it is replaced by the launcher of the game's version. A folder that is already a game conflicts on `oly.env`.

| Option | Meaning |
|---|---|
| `--environment web\|native` | where the game runs. Required |
| `--name <name>` | the game's name. Default: the last part of the directory |
| `--version <version>` | the engine release to start from. Default: the latest release; in [local mode](#local-mode), the version in `project(Oly VERSION ...)` of the checkout |

`oly new` writes the files of [The game template](game-template.md), copies the launcher as `./oly`, runs `npm install` in a web game, and prints `created <name> (<environment>, oly <version>)`. When `npm install` fails, the files stay and `oly new` exits with 1: run `./oly sync` in the directory.

### `oly doctor`

Each line starts with one status, then the tool and what to install:

| Status | Meaning |
|---|---|
| `ok` | the tool is there, at a version `toolchain.env` accepts |
| `old` | older than the minimum, or, for `emcc`, older than `EMSDK_VERSION` |
| `untested` | `emcc` newer than `EMSDK_VERSION` |
| `missing` | not on the `PATH` |
| `wrong` | on Windows, a `g++` that does not target MinGW |

| Check | When | Needs |
|---|---|---|
| `cmake` | always | `CMAKE_MINIMUM` or newer |
| `ninja` | on Windows | `NINJA_MINIMUM` or newer |
| `g++` | desktop game | `GCC_MINIMUM` or newer; on Windows a MinGW `g++`, `MINGW_GCC_MINIMUM` or newer |
| `emcc`, `node`, `npm` | web game | `emcc` at exactly `EMSDK_VERSION` |
| `engine package` | a desktop game that uses the prebuilt engine, outside local mode | nothing: the line says `(present)` or `(the next build downloads it)` |
| `docker compose` | with `--docker` | present; the other checks do not run |

Inside a game, `oly doctor` checks the game's environment, and `OLY_RUNNER=docker` in `oly.env` makes it check only `docker compose`. Outside a game it checks both environments, with the tools of the latest release or, in local mode, of the checkout. `--environment`, `--docker` and `--host` override these. `oly doctor` does not check `curl`, `tar`, `git`, `make`, the X11 and Wayland headers or Wine.

### `oly build`, `oly test` and `oly run`

The options come right after the command name; the first argument that is not an option ends them.

| Option | Meaning |
|---|---|
| `--docker` | runs the task in the Docker image of the pinned version ([Docker](#docker)) |
| `--host` | runs the task with the host tools, even when `oly.env` says `OLY_RUNNER=docker` |
| `--platform windows` | desktop game only: builds the `.exe` with MinGW. On Linux it cross-compiles with `mingw-w64` and runs the tests under Wine |
| `--release` | desktop game only: builds with `CMAKE_BUILD_TYPE=Release`, where `OLY_ASSERT` checks nothing |

A build without `--release` is `Debug`, and `OLY_ASSERT` checks the contract ([Errors](errors.md#at-run-time)). Every build runs at most 6 compile jobs.

Before a host build, `oly` runs the checks of `oly doctor` for the game's environment and stops when one is not `ok`. A `--platform windows` build on Linux checks `cmake` and `x86_64-w64-mingw32-g++-posix` instead.

The build folder depends on the options:

| Folder | Build |
|---|---|
| `build/cmake` | the default |
| `build/cmake-release` | `--release` |
| `build/cmake-windows` | `--platform windows` on Linux |
| `build/cmake-distribution` | `oly package` (`-windows` and `-docker` as above) |
| `<folder>-docker` | the same build in a container, for example `build/cmake-release-docker` |

The game executable is `<folder>/games/<target>` (`.exe` on Windows). A web build also writes `build/web/`: `index.html`, the bundled `main.js`, `<target>.mjs` and `<target>.wasm`.

`oly test` ignores the arguments after the options. `oly run` on a desktop game runs the executable with the arguments after the options; on a web game it serves `build/web/` on port 8000 and ignores them.

A desktop build of a pinned version uses the [prebuilt engine](cmake.md#the-prebuilt-engine). The first build downloads `oly-<version>-<platform>.tar.gz` into `$OLY_HOME/versions/<version>/package/<platform>/`; the images already hold it. The platform is `linux-x64` on Linux, `windows-x64-msvcrt` for `--platform windows` on Linux, and on Windows `windows-x64-ucrt` or `windows-x64-msvcrt`, as the C runtime of `g++`. The engine compiles from source in local mode, and in a game whose `CMakeLists.txt` has no `FIND_PACKAGE_ARGS` ([Use the prebuilt engine](../how-to/upgrade-the-engine.md#use-the-prebuilt-engine)).

A web build always builds `Debug`, and compiles the engine from source. It stops when `EMSDK` is not set, and when `package.json` names `@oly` tarballs of another version than `oly.env`.

### `oly package`

`oly package` takes `--docker`, `--host` and `--platform windows`, as `oly build` does. It does not take `--release`: a package is always a release, and the option stops the command with `a package is always a release: drop --release`. It stops for a web game, and when `OLY_GAME_VERSION` of `oly.env` is missing or has a character other than a letter, a digit, `.`, `+` or `-`.

It configures `build/cmake-distribution` (`-windows` and `-docker` as in [`oly build`](#oly-build-oly-test-and-oly-run)) with `CMAKE_BUILD_TYPE=Release`, `OLY_DISTRIBUTION=ON` and `-g` added to `CMAKE_C_FLAGS_RELEASE` and `CMAKE_CXX_FLAGS_RELEASE`, builds the target `<game>_package` and installs its component ([`OLY_DISTRIBUTION`](cmake.md#oly_distribution)). With `<name>` as `<game>-<version>-<platform>`, where the platform is `linux-x64` or `windows-x64`, it writes:

| Path | What it holds |
|---|---|
| `dist/<name>/` | the stripped executable, `assets/` and `LICENSES.txt` |
| `dist/<name>.zip` | the same folder, zipped |
| `dist/<name>-symbols/<build id>/` | the debug information of this build. Keep it: `oly symbolize` reads the crash log of a player with it |

The three paths are printed. The run builds in `dist/.staging-<pid>/` and moves the result in at the end, so a failure leaves the previous package as it was. A new build of the same version replaces the folder and the zip and adds its own folder to the symbols; the symbols of the earlier builds stay. `oly clean` removes `build/` and keeps `dist/`.

### `oly symbolize`

`oly symbolize <crash.log>` prints the log ([the crash log](native-host.md#the-crash-log)) with each frame of the game's module followed by ` <function> <file>:<line>`. A frame that `addr2line` reports as inlined adds one indented line for each caller. Frames of other modules, and every other line, stay as they are. The options may come before or after the log.

The symbols are in `dist/<game>-<version>-<platform>-symbols/<build id>/`, named after the `game`, `version`, `platform` and `build id` lines of the log. `--symbols <folder>` looks in `<folder>` instead of `dist/`; `<folder>` may also be a `...-symbols` folder, with `<build id>/` right under it. The command exits with 1, naming the build id, when there are no symbols of that build: a wrong line is worse than none.

A frame above 0 holds a return address, so its offset is looked up minus 1. A Windows log adds the `ImageBase` of the symbols file. That needs `x86_64-w64-mingw32-addr2line`, or an `addr2line` that lists `pei-x86-64` in `--help`; without one the command exits with 1 and suggests `--docker`.

`--docker` copies the log, and the symbols when `--symbols` is given, to `build/symbolize/` and runs the command in the `dev` image, which reads both formats. The container sees only the game folder.

The command checks every field of the log before it names a file or runs a tool. A field that does not fit stops it with 64, and no tool runs.

### `oly upgrade`

`oly upgrade [<version>]` moves the game to the release `<version>`, or to the latest release without it. A pre-release such as `0.3.0-rc.1` is older than `0.3.0`. Without `<version>`, a game that pins a version newer than the latest release stops with 64, and nothing changes.

1. Downloads the tools of `<version>`. A version that does not exist leaves the game unchanged.
2. Prints `already on <version>` and stops when `oly.env` pins `<version>`, `./oly` is that version's launcher, and `package.json` (when there is one) names that version's tarballs.
3. Replaces `./oly` with the launcher of `<version>` and writes `OLY_VERSION=<version>` into `oly.env`.
4. Desktop game: prints `oly.env now pins <version>`. Web game: rewrites the two `@oly` tarball URLs of `package.json` and runs `oly sync` of the new version.

The steps of a move: [Upgrade the engine](../how-to/upgrade-the-engine.md).

### `oly self-update`

`oly self-update` replaces the file that is running with the launcher of the latest release, and prints `oly <old> -> <new>`. Through a symbolic link, it replaces the file the link names. The new file keeps the permissions of the old one, and its owner can run it. It prints `already on <version>` when the launcher is the latest, and changes nothing when the launcher is newer than the latest release. A failure leaves the file as it was.

| Refused | Exit | Do instead |
|---|---|---|
| the running file is a game's `./oly`: `oly.env` is beside it | 64 | `./oly upgrade` ([`oly upgrade`](#oly-upgrade)) |
| there is no file, as in `curl ... \| sh` | 64 | download `oly` to a file |
| the launcher comes from an engine checkout: its version is `dev` | 64 | update the checkout with Git |
| the folder of the file is not writable | 1 | make it writable |

## Docker

With `--docker`, or `OLY_RUNNER=docker` in `oly.env`, `oly build`, `oly test` and `oly run` run the same task, with `--host`, in the image `ghcr.io/esliph/oly-<image>:<version>` of the pinned version, with the game mounted at `/game`.

| Game | Image |
|---|---|
| web game | `oly-wasm`; `oly run` publishes port 8000 |
| desktop game | `oly-dev` |
| desktop game with `--platform windows` | `oly-windows`; the tests run under Wine |

`oly run --docker` on a desktop game stops with `a desktop window cannot open in the container`. `oly new`, `oly upgrade`, `oly self-update`, `oly sync`, `oly clean`, `oly platform` and `oly doctor` never start a container; `oly new` and `oly upgrade` of a web game run npm on the host.

## Local mode

When `OLY_ENGINE_DIR` names a checkout of the engine, `oly` runs in local mode. A relative path is relative to the folder where `oly` runs. `oly.env` and `package.json` do not change.

| Part | Pinned version | Local mode |
|---|---|---|
| tools and template | `$OLY_HOME/versions/<version>/` | `tools/oly/` and `templates/game/` of the checkout |
| C++ engine | desktop game: the prebuilt engine of the release; web game: fetched at the tag `v<version>` | the checkout |
| `oly-schema` of a web game | prebuilt, in the tools of the version | built from the checkout into `build/oly-schema/` |
| `oly-schema` of a desktop game | prebuilt, in the engine package | built with the game from the checkout |
| npm packages | the tarballs of the release | the tarballs, with `@oly/core` and `@oly/web-host` compiled from the checkout over them |
| Docker image | `ghcr.io/esliph/oly-*:<version>` | the same image, with the checkout mounted at `/oly` |

`node_modules/.oly-install` records the platform and the mode of the last `oly sync`. When either changes, the next `oly sync` removes `node_modules` and installs again. The tasks: [Build with an engine checkout](../how-to/build-with-an-engine-checkout.md).

## Environment variables

| Variable | Meaning |
|---|---|
| `OLY_ENGINE_DIR` | an engine checkout: [local mode](#local-mode) |
| `OLY_HOME` | where `oly` keeps the downloaded versions, with their engine packages. Default: `~/.oly` |
| `OLY_RELEASE_URL` | where `oly` downloads releases from. Default: `https://github.com/esliph/oly/releases` |
| `OLY_PACKAGE_DIR` | set in the images `oly-dev` and `oly-windows`: the folder of their engine package. When it is set, `oly` never downloads one |
| `EMSDK` | set by emsdk's `emsdk_env.sh`; a web build on the host needs it |

The keys of `oly.env` are in [The game template](game-template.md#olyenv).

## See also

- [The game template](game-template.md): the files of a new game.
- [Errors](errors.md#oly): the messages of `oly`.
- [Upgrade the engine](../how-to/upgrade-the-engine.md), [Set up the CI of a game](../how-to/set-up-game-ci.md) and [Build with an engine checkout](../how-to/build-with-an-engine-checkout.md).
