# Phase 7b: the distribution build — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `oly package` writes a folder, a `.zip` and separate symbols for a desktop game; the packaged game finds its assets from any folder and leaves a crash log that `oly symbolize` makes readable.

**Architecture:** CMake describes the package (install rules per game target); `oly package` configures, builds, installs and zips. The engine's libraries stay the same: a generated source file, `buildInfo()`, tells `native_host` at run time that this is a distribution. The crash handler writes module offsets plus a build id, and the symbols folder is keyed by that build id.

**Tech Stack:** C++23 (the features `engine/runtime/core/tests/cpp23.cpp` probes), CMake 3.25+, POSIX sh, GCC 14, MinGW, SDL3, binutils, doctest, Wine.

**Spec:** `docs/superpowers/specs/2026-12-17-phase7b-distribution-design.md`. Executors read both.

## Before Task 1

- Phase 7a is closed: its gate is recorded in `ab8598d`, and its last fix is `1d53075`. `--trace` exists in `games/enxame/native/command_line.cpp` and `native/headless.cpp`, which Task 9 needs.
- Since this plan was first written (`6699e41`), `develop` moved to C++23 (`3e8d2f0`) and plugins take a `Config` (`c87b908`, `d027cde`). `runGame` now calls `game.configurePlugins(configs)` before `setUpGame(engine, std::move(configs))`, and `PluginConfigs::checkAllTaken` asserts when a config is left for a plugin the game does not turn on. Tasks 1, 3, 8 and 9 below account for it.

## What I tested in the images, and what it decides

- **D1.** The `dev` image links executables at a fixed address (not PIE), so the load bias is 0. On Linux, an offset in the log is `address - load bias`, which `addr2line` takes as is. On Windows it is `address - module base`, and `symbolize` adds `ImageBase`, read with `objdump -p`.
- **D2.** glibc's `backtrace()` loads `libgcc_s.so.1` at run time, which breaks "only the C library". The Linux walk uses `_Unwind_Backtrace`, which works from the static `libgcc` and crosses the signal frame.
- **D3.** Under Wine the exception filter ran twice for one crash. The handler writes one log per process.
- **D4.** MinGW's `--only-keep-debug` file gave the right function and line, and the build id survives `strip` on both platforms. The spec's fallback for Windows symbols is not needed.
- **D5, departure from gate 4.** The containers run as root, which ignores read-only folders. Linux tests that case end to end as user 65534 (`setpriv`). On Windows a unit test covers the folder choice. My attempt to run Wine as that user printed nothing.
- **D6, addition.** A game that ships `inspector_imgui` in `PLUGINS` gets Dear ImGui's license in `LICENSES.txt`.

## Global Constraints

- Toolchain only through `./spur` in Git Bash. There is no C++ compiler on the host.
- `oly build`, `oly test` and `oly run`, with or without `--release`, build and behave as before.
- The engine's libraries get no definition and no generated code for a distribution. Only `-g` differs.
- `engine/` never names a game and never depends on `plugins/`. No 2D-only rule enters the core.
- `OLY_GAME_VERSION` matches `[0-9A-Za-z][0-9A-Za-z.+-]*`. The template starts at `0.1.0`. Only `oly package` requires it.
- Usage errors exit with 64, failures with 1. `<platform>` is `linux-x64` or `windows-x64`.
- The log holds no user name, environment variable, command line or full path.
- Each public API change updates `docs/` and `CHANGELOG.md` `## Unreleased` in its own task, following `docs/reference/contributor/docs-style.md`.
- New C++ tests go through the `add-test-case` skill. Run `./spur format <files>` before each commit.
- Style for every implementer: no comment by default, only a reason, a measurement or a silent trap. Blank lines separate steps, never after `{` or before `}`. Full names. Braces always.
- Commits end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Review Focus

1. **The game sits in a folder with accents or spaces** (`C:\Usuários\João\Meu jogo`): assets load and the log is written. Tasks 3, 4 and 8.
2. **A crash log edited or broken by the player** (CRLF, `../` in the version, text in an offset): `symbolize` refuses it, and never uses it to build a path or a command. Task 7.
3. **Two crashes in the same second, or two threads crashing at once**: no log is overwritten or mixed. Task 4.
4. **Packaging while the old package is open in Windows**: exits 1 with a message, and the old `.zip` stays. Task 6.
5. **The engine's source has no `.git` but sits inside the game's repository**: the commit is `unknown`, never the game's commit. Task 2.

---

### Task 1: `DEV_PLUGINS` and `OLY_DISTRIBUTION`

**Files:**
- Modify: `cmake/OlyOptions.cmake`, `cmake/OlyPlugin.cmake`, `cmake/OlyGame.cmake`, `CMakeLists.txt` (test list)
- Test: `cmake/tests/plugin_order.cmake`
- Docs: `docs/reference/cmake.md`, `docs/reference/errors.md`, `docs/how-to/use-a-plugin.md`, `docs/how-to/debug-the-world.md`, `CHANGELOG.md`

**Interfaces, produces:**
- `option(OLY_DISTRIBUTION ... OFF)`. The configure stops under Emscripten, or when `CMAKE_BUILD_TYPE` is not `Release`.
- `oly_select_plugins(<outputVariable> <distribution> PLUGINS <p...> DEV_PLUGINS <p...>)`: `PLUGINS` then `DEV_PLUGINS`; with `<distribution>` true, only `PLUGINS`.
- `oly_add_game(... [DEV_PLUGINS <p...>])`, and `OLY_DEV_PLUGINS=1|0` as a `PRIVATE` definition of the game's target, web included.

- [ ] **Step 1: Write the failing cases** in `plugin_order.cmake` and the root list, with `b` depending on `a`:
  - `dev_after_plugins`: PLUGINS `c`, DEV `b`, distribution off → `order=[c,a,b]`
  - `dev_left_out`: the same with distribution on → `order=[c]` (`a` is left out too)
  - `dev_listed_twice`: `a` in both → `development plugin a is also in PLUGINS`
  - `dev_needed`: PLUGINS `b`, DEV `a`, distribution off → `plugin b is in PLUGINS and depends on the development plugin a`
- [ ] **Step 2: Run** `./spur test -R '^oly\.cmake\.plugin_order'`. Expected: the four new cases FAIL.
- [ ] **Step 3: Implement.** The dimension's plugin counts as the first of `PLUGINS`. The refusal of `essentials2d` and `essentials3d` also covers `DEV_PLUGINS`. Both conflict checks run in every build. The generated `setUpGame` emits `installPluginFrom<P>` only for the selected plugins, so a development plugin left out never takes its `Config`.
- [ ] **Step 3b: Docs note.** `use-a-plugin.md` says that a `configurePlugins` setting the `Config` of a development plugin goes inside `#if OLY_DEV_PLUGINS`: outside it, the distribution does not compile, since the plugin's headers are not linked.
- [ ] **Step 4: Run** the same command. Expected: PASS.
- [ ] **Step 5: Docs, then commit** `feat(cmake): leave development plugins out of a distribution`.

### Task 2: the build information

**Files:**
- Create: `cmake/OlyBuildInfo.cmake`, `engine/runtime/app/include/oly/app/build_info.hpp`
- Modify: `CMakeLists.txt`, `cmake/OlyGame.cmake`, `cmake/tests/consumer/native/main.cpp`, `engine/environments/native/host/tests/game.cpp`
- Test: `cmake/tests/build_info.cmake`
- Docs: `docs/reference/cmake.md`, `docs/reference/cpp/engine-and-systems.md`, `CHANGELOG.md`

**Interfaces, produces:**

```cpp
namespace oly::app {
  struct BuildInfo {
    const char* game;
    const char* gameVersion;
    const char* engineVersion;
    const char* engineCommit;
    bool distribution;
  };

  const BuildInfo& buildInfo() noexcept;
}
```

- `oly_engine_commit(<outputVariable> <sourceDirectory>)`: 40 hex digits, `-dirty` added when tracked files changed, or `unknown`.
- `oly_game_version(<outputVariable> <oly.env path>)`: empty when the file or the key is missing; the last line counts; a value outside the pattern stops the configure.
- The generated file is `<target>_generated/build_info.generated.cpp`. No other generated file depends on it.

- [ ] **Step 1: Write the failing tests.** `build_info.cmake` builds scratch folders:
  - a clean repository gives its commit; a changed tracked file adds `-dirty`
  - a folder without `.git` inside another repository gives `unknown`
  - `OLY_GAME_VERSION=1.0.0+b1` with CRLF gives `1.0.0+b1`; a missing key gives empty; `1/0` stops with `OLY_GAME_VERSION`
  - The consumer's `main.cpp` returns 1 unless `game` is `consumer`, `gameVersion` is empty and `distribution` is false.
- [ ] **Step 2: Run** `./spur test -R '^oly\.cmake\.build_info'` and `./spur subproject-test native`. Expected: FAIL.
- [ ] **Step 3: Implement.** The commit counts only when `git rev-parse --show-cdup` is empty, which proves the folder is the root of its repository. Compute it in the engine's scope and store it as `CACHE INTERNAL`, since `PROJECT_SOURCE_DIR` inside `oly_add_game` is the game. Read `${CMAKE_SOURCE_DIR}/oly.env` and add it to `CMAKE_CONFIGURE_DEPENDS`. `tests/game.cpp` defines `buildInfo()` by hand, with a value the tests can change.
- [ ] **Step 4: Run** both commands, then `./spur subproject-test web`. Expected: PASS.
- [ ] **Step 5: Docs, then commit** `feat(app): tell a game its version, the engine's commit and the kind of build`.

### Task 3: the host in a distribution

**Files:**
- Create: `engine/environments/native/host/include/oly/native_host/detail/distribution.hpp`, `src/distribution.cpp`, `tests/distribution.cpp` (both in the same module)
- Modify: `game.hpp` and `src/game.cpp` of the module, `tests/CMakeLists.txt`, `tests/game.cpp`, `cmake/OlyGame.cmake`
- Docs: `docs/reference/native-host.md`, `docs/how-to/load-assets.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: `oly::app::buildInfo()`.
- Produces, in `oly::native_host::detail`:
  - `std::filesystem::path executableFolder()`, empty when SDL cannot tell
  - `oly::app::EngineConfig distributionConfig(oly::app::EngineConfig config, const std::filesystem::path& folder)`
  - `using ShowMessage = void (*)(const char* title, const char* message);`
  - `int runGameFromCommandLine(int, char**, std::unique_ptr<Game> (*construct)(), ShowMessage show = &showMessageBox)`

- [ ] **Step 1: Write the failing tests:**
  - `distributionConfig` turns `"assets"` into `<folder>/assets`, keeps an absolute root, sets `assetPollMilliseconds` to 0, and keeps the root when the folder is empty
  - with a folder named `João jogo`, a `FileSource` on the resulting `assetRoot` reads a file (the read returns `std::expected` since `4463602`: check `has_value()`)
  - an exception in a distribution without `--frames` calls `show` once with the window's title and `what()`
  - with `--frames 1`, or outside a distribution, `show` is never called; all cases return 1
- [ ] **Step 2: Run** `./spur native-games-test -R '^native_host\.'`. Expected: FAIL to compile.
- [ ] **Step 3: Implement.** `runGame(Game&, RunOptions)` applies `distributionConfig` to a copy of `game.engineConfig()` before it builds the `Engine`, so both overloads get it; the order `installWindow`, `configurePlugins`, `setUpGame`, `onStart` stays as it is. Convert SDL's UTF-8 path through `char8_t`, and write `assetRoot` back as UTF-8. `oly_add_game` sets `WIN32_EXECUTABLE` in a native distribution.
- [ ] **Step 4: Run** the same command and `./spur windows-test -R '^native_host\.'`. Expected: PASS.
- [ ] **Step 5: Docs, then commit** `feat(native_host): find the assets beside a packaged game`.

### Task 4: the crash log

**Files:**
- Create in `native_host`: `include/oly/native_host/crash_handler.hpp`, `include/oly/native_host/detail/crash_log.hpp`, `src/crash_log.cpp`, `src/crash_handler_linux.cpp`, `src/crash_handler_windows.cpp`
- Test: `tests/crash_log.cpp`, `tests/crash_child.cpp`, `tests/check_crash.cmake`
- Modify: `src/game.cpp`, `tests/CMakeLists.txt`
- Docs: `docs/reference/native-host.md`, `docs/reference/limits.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: `buildInfo()`, `executableFolder()`.
- Produces: `void oly::native_host::installCrashHandler();`, which works in any build and does nothing the second time; `std::filesystem::path detail::chooseCrashFolder(const std::filesystem::path& executableFolder, const char* game)`.
- Produces this format, which Task 7 reads. Times are UTC, and the file is `crash-20261217-140534.log`:

```
oly crash log 1
game: meu_jogo
version: 1.0.0
engine: 0.2.0 829e67d...
platform: windows-x64
module: meu_jogo.exe
build id: 274625d2b8df7d24cea2221b0290de34
date: 2026-12-17T14:05:34Z
error: exception 0xc0000005 at 0x0
thread: 1234
frame 0: meu_jogo.exe+0x1690
frame 1: KERNEL32.dll+0x14819
```

- [ ] **Step 1: Write the failing tests.**
  - `crash_log.cpp`: the exact text above from fixed values; a buffer that is too small cuts at a whole line; `chooseCrashFolder` gives the executable's folder when it can create a file there, and the data folder when it cannot.
  - `check_crash.cmake` runs the child in modes `main`, `pool`, `abort`, `terminate`, `overflow` (main thread) and `two_threads`, from a folder named `João jogo`. Each leaves one log with every field, at least two frames, and the exit of an unhandled crash.
  - `same_second`: a log with that name already exists, so the new one ends in `-2.log` and the old one is unchanged.
- [ ] **Step 2: Run** `./spur native-games-test -R '^native_host\.crash'`. Expected: FAIL to compile.
- [ ] **Step 3: Implement the shared part.** Everything up to `build id` is formatted into a static buffer at install. The folder is also chosen at install, and `SDL_GetPrefPath` is called only when the first folder fails, because it creates one. Module names are file names without their folder.
- [ ] **Step 4: Implement Linux.** `sigaction` with `SA_SIGINFO | SA_ONSTACK` and a static 64 KiB stack for the main thread. Call `_Unwind_Backtrace` once at install. Frames start at the instruction pointer of the signal context. Read the build id from `PT_NOTE`. Create the file with `O_EXCL`.
- [ ] **Step 5: Implement Windows.** `SetUnhandledExceptionFilter` plus `signal(SIGABRT)`, walking with `RtlLookupFunctionEntry` and `RtlVirtualUnwind`. `SetThreadStackGuarantee` covers the overflow. Read the build id from the `RSDS` entry, with its first three fields as integers, which is how `objdump -p` prints it. Use `CreateFileW` with `CREATE_NEW`.
- [ ] **Step 6: Implement the end of a crash, on both.** An atomic holds the thread that writes. The same thread crashing again restores the previous handlers and returns. Another thread waits. After the log, restore the previous handlers, so the process ends as without ours.
- [ ] **Step 7: Install it** in `runGameFromCommandLine`, before the game's constructor, and in `runGame(Game&, RunOptions)`, only in a distribution.
- [ ] **Step 8: Run** the Linux command and `./spur windows-test -R '^native_host\.'`. Expected: PASS.
- [ ] **Step 9: Docs, then commit** `feat(native_host): write a log when a packaged game crashes`.

### Task 5: the package rules in CMake

**Files:**
- Create: `cmake/OlyPackage.cmake`, `cmake/package/split_symbols.cmake`, `cmake/licenses/gcc-runtime.txt`, `cmake/licenses/mingw-w64-runtime.txt`
- Modify: `cmake/OlyGame.cmake`, `cmake/Dependencies.cmake` (record the paths of SDL's and ImGui's licenses), `plugins/inspector_imgui/native/CMakeLists.txt`, `CMakeLists.txt`
- Test: `cmake/tests/package/` (a small project) and a `subproject-package` task in `Spurfile`
- Docs: `docs/reference/cmake.md`, `docs/reference/errors.md`, `docs/reference/contributor/commands.md`, `CHANGELOG.md`

**Interfaces, produces:**
- `oly_game_assets(<target> DIRECTORY <folder> [DEPENDS <targets...>])`, called after `oly_add_game`. Without it, `${CMAKE_SOURCE_DIR}/assets` is used when it exists.
- Target `<target>_package`: the game plus the `DEPENDS` of its assets.
- `cmake --install <build> --component <target>_package --prefix <stage>` writes `<stage>/package/` (executable, `assets/`, `LICENSES.txt`) and `<stage>/symbols/<build id>/<executable>.debug`.

- [ ] **Step 1: Write the failing test.** `subproject-package` configures the project with `-DOLY_DISTRIBUTION=ON` and `Release`, builds `<target>_package`, installs, and checks:
  - the three entries exist, and an asset generated by a target is there
  - the executable has no `.debug_info`, the symbols file has it, and both give the same build id
  - `ldd` lists no `libstdc++` and no `libgcc_s`
  - a declared folder that does not exist makes the install fail and names the folder
- [ ] **Step 2: Run** `./spur subproject-package`. Expected: FAIL.
- [ ] **Step 3: Implement.** Rules exist only with `OLY_DISTRIBUTION`, and are written at the end of the directory with `cmake_language(DEFER)`, so `oly_game_assets` can come later. The folder accepts generator expressions. Link options, on the game's target only: `-Wl,--build-id=sha1`, plus `-static-libstdc++ -static-libgcc` on Linux or `-static` on MinGW.
- [ ] **Step 4: Implement the split**: `objcopy --only-keep-debug`, then `strip`, on the installed copy. An empty build id, or a missing `CMAKE_OBJCOPY`, `CMAKE_STRIP` or `CMAKE_OBJDUMP`, stops with its name.
- [ ] **Step 5: Implement `LICENSES.txt`**: the engine, SDL3, the GCC runtime, mingw-w64 on Windows only, and the `OLY_PLUGIN_LICENSE_<name>` of each plugin that ships. Copy the runtime texts verbatim from the images (`/usr/share/doc/mingw-w64-common/copyright` and the GCC Runtime Library Exception).
- [ ] **Step 6: Run** `./spur subproject-package` and `./spur subproject-test`. Expected: PASS.
- [ ] **Step 7: Docs, then commit** `feat(cmake): describe what goes into a game's package`.

### Task 6: `oly package`

**Files:**
- Modify: `tools/oly/Spurfile`, `templates/game/common/oly.env`, `templates/game/common/gitignore`
- Test: `tools/oly/tests/package_test.sh`, `tools/oly/tests/new_test.sh`
- Docs: `docs/reference/cli.md`, `docs/reference/errors.md`, `docs/reference/game-template.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: the target, component and layout of Task 5.
- Produces: `dist/<OLY_GAME>-<version>-<platform>/`, its `.zip`, and `dist/<OLY_GAME>-<version>-<platform>-symbols/<build id>/`.

- [ ] **Step 1: Write the failing tests**, with a stub `cmake` like the one in `configure_test.sh` that also fakes `--install`:
  - the directory is `build/cmake-distribution`, then `-windows`, then `-docker`
  - the configure has `Release`, `-DOLY_DISTRIBUTION=ON` and `-O3 -DNDEBUG -g` in `CMAKE_C_FLAGS_RELEASE` and `CMAKE_CXX_FLAGS_RELEASE`; only `<target>_package` is built, and `ctest` never runs
  - `--release`, `--bogus`, a web game, and a missing or invalid `OLY_GAME_VERSION` exit 64, also with `--docker`, and no container starts
  - a second run with another build id keeps both symbols folders; another version or platform is untouched
  - a failed install or zip leaves the old package as it was and no `.staging-*`
  - an old folder that cannot be removed exits 1 and keeps the old `.zip`
  - `oly clean` keeps `dist/`; `oly new` writes `OLY_GAME_VERSION=0.1.0` and ignores `dist/`
- [ ] **Step 2: Run** `./spur oly-tools-test`. Expected: FAIL.
- [ ] **Step 3: Implement.** Validate before `_start`, which is what starts the container. Pass the flags through `CMAKE_*_FLAGS_RELEASE`, not `CMAKE_*_FLAGS`, which would erase `-D__USE_MINGW_ANSI_STDIO=1` of the MinGW toolchain file. Assemble in `dist/.staging-<pid>/`, zip there with `cmake -E tar cf <name>.zip --format=zip <name>`, then move. Print the three paths.
- [ ] **Step 4: Run** `./spur oly-tools-test`. Expected: PASS.
- [ ] **Step 5: Docs, then commit** `feat(oly): package a desktop game`.

### Task 7: `oly symbolize`

**Files:**
- Modify: `tools/oly/Spurfile`
- Test: `tools/oly/tests/symbolize_test.sh`
- Docs: `docs/reference/cli.md`, `docs/reference/errors.md`, `CHANGELOG.md`

**Interfaces:** consumes the log of Task 4 and the folders of Task 6. Produces the log on stdout, with each frame of `module` followed by ` <function> <file>:<line>`, and inlined callers on indented lines.

- [ ] **Step 1: Write the failing tests**, with stub `addr2line` and `objdump`:
  - frame 0 looks up its offset; every other frame looks up its offset minus 1, since it holds a return address
  - a Windows log adds `ImageBase`; a Linux log does not
  - frames of other modules are printed unchanged
  - no symbols for the build id: exits 1 and names the build id; `--symbols <folder>` is used instead of `dist/`
  - a CRLF log works
  - `version: ../../x`, an offset `0x1;ls` and a first line other than `oly crash log 1` exit 64 and run no tool
  - options work before and after the log
- [ ] **Step 2: Run** `./spur oly-tools-test`. Expected: FAIL.
- [ ] **Step 3: Implement.** Check every field against its pattern before use. For a Windows log, use `x86_64-w64-mingw32-addr2line`, else an `addr2line` whose `--help` lists `pei-x86-64`. No fitting tool exits 1 and suggests `--docker`. With `--docker`, copy the log and the symbols to `build/symbolize/`, since the container sees only the game, and use the `dev` image, which reads both formats.
- [ ] **Step 4: Run** `./spur oly-tools-test`. Expected: PASS.
- [ ] **Step 5: Docs, then commit** `feat(oly): turn a crash log into functions and lines`.

### Task 8: the package test from a player's side

**Files:**
- Create: `tools/oly/tests/fixture/package_game/` (`desktop/main.cpp`, `cmake/game.cmake`, `assets/greeting.txt`), `tools/oly/tests/package_run.sh`
- Modify: `Spurfile` (`consumer-package`, `consumer-package-windows`, and `consumer-test package`), `.github/workflows/release.yml` (both in the `engine` matrix)
- Docs: `docs/reference/contributor/commands.md`, `docs/explanation/architecture/build-and-tests.md`

**Interfaces:** consumes Tasks 1 to 7. The fixture loads `greeting.txt` through the default `assetRoot`, prints it, and crashes as `OLY_TEST_CRASH=main|pool|abort` says, in a function named `crashOnPurpose`.

- [ ] **Step 1: Write `package_run.sh <linux|windows>`.** It creates a game with `oly new`, copies the fixture over it, packages it, extracts the zip with `cmake -E tar xf` into `/tmp/João jogo/`, runs it from `/`, and checks:
  - with `--frames 5` it exits 0 and the asset's text reaches a file the fixture writes
  - each crash mode leaves a log, and `oly symbolize` prints `crashOnPurpose` and `main.cpp:`
  - after a changed second package of the same version, the first log is still readable; with its symbols deleted, `symbolize` exits 1
  - Linux: as user 65534 with a read-only folder, the log is in the data folder
  - Windows: `objdump -p` lists no MinGW DLL
  - a plugin in both lists, and a `PLUGINS` entry that needs a development plugin, stop the configure
  - the fixture's `configurePlugins` sets a development plugin's `Config` inside `#if OLY_DEV_PLUGINS`; `oly test` passes (no leftover config) and the package builds
- [ ] **Step 2: Run** `./spur consumer-package`, then `./spur consumer-package-windows`. Fix what fails in the task that owns it. Expected: PASS.
- [ ] **Step 3: Run** `./spur consumer-test native`. Expected: PASS.
- [ ] **Step 4: Docs, then commit** `test(oly): package a game and run it as a player`.

### Task 9: the Enxame

**Files:**
- Modify in `games/enxame/`: `oly.env`, `.gitignore`, `cmake/game.cmake`, `desktop/frame_report.cpp`, `native/command_line.cpp`, `native/headless.cpp`
- Create: `games/enxame/tests/package_gate.sh`

**Interfaces:** consumes `DEV_PLUGINS`, `OLY_DEV_PLUGINS`, `oly_game_assets` and `oly package`. Produces `sh games/enxame/tests/package_gate.sh linux|windows`, run inside the `dev` or the `windows` image.

- [ ] **Step 1: Write the gate script.** It builds `--release` and the package, extracts the zip outside the checkout, and runs both executables with 1 and 8 threads, comparing `measures.worldHash`:
  - size and steps: S1 1000/120, S2 50000/120, S3 10000/120, S5 2000/10000, S6 1000/120, S7 10000/1700, S8 2000/60, S8w 2000/100
  - S8 must not give `0xcbf29ce484222325`, the hash of an empty world
  - S4 at size 1000: both worlds restore like the saved ones
  - `nm -C` on the symbols finds no `oly::inspector`, `oly::profiler` or `ImGui`
  - `--trace` exits 64 with `this build has no profiler`
  - Linux only: `--frames 120` from `/` with `SDL_VIDEO_DRIVER=offscreen` exits 0, and `--frame-report` writes its file
- [ ] **Step 2: Run** `./spur dev sh games/enxame/tests/package_gate.sh linux`. Expected: FAIL, no `OLY_GAME_VERSION`.
- [ ] **Step 3: Implement.** Add `OLY_GAME_VERSION=0.1.0`. Move `inspector_imgui` and `profiler` to `DEV_PLUGINS` in the native target; in the web one, only `profiler`. Declare the assets as `$<TARGET_FILE_DIR:enxame>/assets` with `DEPENDS enxame_assets`. Put `#if OLY_DEV_PLUGINS` around plugin code: the includes and uses in `frame_report.cpp` and `headless.cpp`, and any `Config` of `profiler` or `inspector_imgui` a `configurePlugins` sets (none today, but `fb0ce72` and `96e0aca` added them). Without plugins, `ReportFrame` comes after `oly::app::Render`.
- [ ] **Step 4: Run** the gate on both platforms, and the Enxame's own tests with `oly test` and `oly test --release`. Expected: PASS, with every recorded hash unchanged.
- [ ] **Step 5: Commit** `feat(enxame): package the game without its development plugins`.

### Task 10: the gate and the closing docs

**Files:**
- Create: `docs/how-to/package-a-game.md`
- Modify: `docs/README.md`, `docs/explanation/architecture/publishing.md` ("Game builds are `Debug`"), `docs/explanation/architecture/decisions.md`, `docs/reference/limits.md`, `docs/reference/glossary.md`, `docs/reference/benchmarks/enxame/README.md`, `CHANGELOG.md`

- [ ] **Step 1: Run every suite:** `./spur test`, `./spur native-games-test`, `./spur windows-test`, `./spur games-test`, `PRESET=wasm-debug ./spur test`, `./spur oly-tools-test`, `./spur subproject-test`, `./spur consumer-test`, `./spur format-check`. Expected: PASS.
- [ ] **Step 2: Measure the minimum glibc** of both packages with `objdump -T <executable>`, taking the highest `GLIBC_` version. A small test program asked for 2.38. Write the measured value and its date in `limits.md`.
- [ ] **Step 3: Ask the user to check by hand on Windows**, from Explorer and without MinGW on the `PATH`: the Enxame's window opens with no console, and the sprites are drawn. Ask about a real GPU on Linux if one is available.
- [ ] **Step 4: Write the docs of the spec's §6.** `decisions.md` gets the three choices of §4. `limits.md` gets what the log does not catch, desktop only, and the rows "prebuilt engine | 7c" and "MSVC | 7d".
- [ ] **Step 5: Run** `./spur dev python3 -I tools/check_links.py --root .`. Expected: no broken link.
- [ ] **Step 6: Record** the gate's results in the Enxame's benchmark page, then commit `docs: the distribution build`.

## Execution

I recommend **subagent-driven**: ten tasks with clear interfaces, and a mistake in the crash handler or the package only shows on a player's machine, so a review per task pays off. The alternative is **native**: I do every task in this session, with one review at the end.
