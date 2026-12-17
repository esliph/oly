# Oly — phase 7b: the distribution build — design

Date: 2026-12-17. Written on `feature/engine-AAA` at `829e67d`, while phase 7a is being implemented. Second part of
roadmap phase 7 (`2026-11-24-aaa-roadmap-design.md`, called *the roadmap* below). It starts from §9 of
`2026-12-16-phase7a-profiler-design.md` and replaces that section where the two differ (§10). Its gate is the release half
of row 16 of the roadmap's acceptance matrix: every scenario runs in the build that ships.

Marking as in the roadmap: **[user decision]**, **[author decision]**, **[fact]**, **[inference]**, **[hypothesis]**.
**[proposal, agreed]** is a proposal of the author that the user read and approved in the conversation.

## 1. Intent

A developer runs one command and gets a folder and a `.zip` to hand to a player who has neither the repository nor a
toolchain. The player extracts it and opens the game. When the game crashes, it leaves a log the developer can turn into
function names and lines.

Today the closest thing is `oly build --release`: an executable in `build/cmake-release/games/`, with the developer's
plugins in it, that looks for its assets in the folder it was called from **[fact]**.

## 2. Goals, non-goals, anti-goals

Goals:

- `oly package` writes, for one platform per run, `dist/<game>-<version>-<platform>/`, its `.zip` and a separate symbols
  folder.
- The packaged game starts from any working folder and finds its assets.
- Plugins for development (inspector, profiler) are not in the package **[user decision]**.
- A crash leaves a log with the game's version, the engine's commit and the call stack, and `oly symbolize` makes it
  readable.

Non-goals:

- Installer, signing, icon, store integration, automatic updates, sending a crash log anywhere.
- Web games: `oly package` refuses them.
- A prebuilt engine for developers (7c) and MSVC (7d). See §10.
- Running on Linux distributions older than the build image's glibc. 7b measures and documents the minimum (§5.6).

Anti-goals (the phase fails even if it works):

- The simulation of the packaged game differs from the measurement build: same scenario, other hash.
- `oly build`, `oly test` and `oly run`, with or without `--release`, change what they build or how the game behaves.
- The engine names a game, or a 2D-only rule enters the core (roadmap rule 1).
- The engine's libraries need other generated code or other definitions for a distribution build. 7c will ship them
  compiled, so the difference in behaviour belongs to the game's target and to data read at run time (§5.3). Debug
  information is not such a difference (§5.6).

## 3. Constraints

- **[fact]** `--release` already turns `OLY_ASSERT` off: `OlyOptions.cmake` derives it from `CMAKE_BUILD_TYPE`. What a
  distribution adds is packaging, the plugin filter, the separate symbols and the host's behaviour.
- **[fact]** SDL3 is linked statically (`cmake/Dependencies.cmake`), and the MinGW toolchain file links everything with
  `-static`. A host MinGW build on Windows does not use that file, so it has no `-static`. There is no SDL library to copy.
- **[fact]** `EngineConfig::assetRoot` is `"assets"`, relative to the working folder. The Enxame works around it with the
  folder of `argv[0]` (`games/enxame/native/command_line.cpp`).
- **[fact]** `oly.env` holds `OLY_VERSION`, the engine's. A game declares no version of its own.
- **[fact]** Nothing sets `WIN32_EXECUTABLE`: a Windows game opens a console beside its window.
- **[fact]** `runGame<G>(argc, argv)` catches `std::exception`, prints it to stderr and returns 1. With no console nobody
  reads that.
- **[fact]** The `dev` image is Debian 13 with glibc 2.41, newer than Ubuntu 24.04's 2.39. It has `addr2line`, `objcopy`
  and `unzip`, and no `zip`.
- **[fact]** The Enxame's world hash folds entities and components, not plugins or systems (`world_hash.cpp`), so leaving
  a plugin out does not change it by construction.
- **[fact]** `games/enxame/desktop/frame_report.cpp` names `inspector_imgui::Overlay`, so it does not compile without that
  plugin.
- **[fact]** `oly` runs on Linux and on Windows in Git Bash, with host tools or in a container (`--docker`). Every new task
  follows `_start` in `tools/oly/Spurfile`.

## 4. Approaches

**Who knows how to assemble the package.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| 1 | CMake describes what goes in; `oly package` configures, builds, installs and zips | a game that generates its assets declares them in its own CMake; 7c and 7d reuse the rules; the logic is in two places | **chosen [user decision]** |
| 2 | The `oly` script copies, strips and zips | fastest to write and in one file; the script guesses where generated assets are, and MSVC needs a second path for symbols | rejected |
| 3 | CPack | has a zip generator, and installers later; more configuration, and installers are out of scope | rejected |

**How development plugins stay out.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | The game marks them, and the package never has them | a player cannot edit the world or pay for the timing; game code that uses them must compile without them | **chosen [user decision]** |
| B | They ship | simplest; every player gets the panel | rejected |
| C | An option per package | covers a tester's build; two variants to test | rejected |

**How the engine learns that it runs in a distribution.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| i | Data in a source file generated for the game, read by the host at run time | the engine's libraries are the same in every Release build, which 7c needs | **chosen [author decision]** |
| ii | A compile definition on the engine's targets | a branch less at start; 7c would ship one more variant of each library | rejected |

## 5. The design

### 5.1 `oly package`

```
oly package [--docker|--host] [--platform windows]
```

- Takes the options of `oly build` except `--release`, which it refuses, since a package is always a release. A web game,
  an unknown option or a missing `OLY_GAME_VERSION` exits with 64.
- Configures `build/cmake-distribution` (plus `-windows` and `-docker`, as `_cmake_directory` composes them) with
  `CMAKE_BUILD_TYPE=Release` and `-DOLY_DISTRIBUTION=ON`, and builds only what the package holds: the game and the targets
  its assets depend on. It runs no test.
- Installs into `dist/` and zips with `cmake -E tar --format=zip`, so no `zip` tool is needed **[author decision]**. The
  zip has one root folder, the package's, and keeps the executable bit on Linux.
- Replaces an earlier package of the same name, version and platform, and touches no other. It assembles beside the final
  place and moves in whole, so a failed run leaves no half package **[author decision]**.
- Keeps the symbols of earlier builds, one folder per build id: packaging `1.0.0` twice must not make the crash logs of the
  first zip unreadable **[author decision]**. The developer deletes the ones no longer needed.
- Prints the paths it wrote.

```
dist/
  meu_jogo-1.0.0-windows-x64/
    meu_jogo.exe
    assets/
    LICENSES.txt
  meu_jogo-1.0.0-windows-x64.zip
  meu_jogo-1.0.0-windows-x64-symbols/
    <build id>/
```

The name is `OLY_GAME`, the CMake target, as the executable's already is **[author decision]**. `<platform>` is `linux-x64`
or `windows-x64`. `oly clean` keeps removing only `build/`. The template's `gitignore` gains `dist/`.

`LICENSES.txt` holds the notices of what the executable links statically: the engine, SDL3 and the compiler's runtime
**[author decision]**: the MIT license of some of them asks for it. The game's own license is the game's business.

### 5.2 What the game declares

- **Version.** `OLY_GAME_VERSION` in `oly.env` **[proposal, agreed]**, matching `[0-9A-Za-z][0-9A-Za-z.+-]*`. The template
  starts at `0.1.0`. Only `oly package` requires it: an existing game keeps building without it.
- **Development plugins.** `oly_add_game(... DEV_PLUGINS <p...>)` **[proposal, agreed]**. Outside a distribution they behave
  exactly as if they were in `PLUGINS`, after it. In a distribution they are not installed, linked or merged into the
  schema. The game's target always gets `OLY_DEV_PLUGINS`, 1 or 0, and the game wraps code that uses one in
  `#if OLY_DEV_PLUGINS`.
  - A plugin in both lists stops the configure. So does, in every build, a `PLUGINS` entry that depends on a `DEV_PLUGINS`
    entry: it would bring it into the package **[author decision]**.
  - A dependency reached only through `DEV_PLUGINS` is left out as well.
- **Assets.** With nothing declared, the game's `assets/` folder at its root goes to the package's `assets/`, if it exists.
  A game whose assets are elsewhere, or generated by the build, names the folder and the targets that fill it, in a call
  beside `oly_add_game` **[author decision]**. An asset folder that was declared and does not exist stops the packaging.

### 5.3 The build information

`oly_add_game` generates one more source file, with the game's build information: name, game version (empty when not
declared), engine version, engine commit and whether this is a distribution **[author decision]**. The host reads it; a game
may read it too, for example to print its version. It is a file of its own and nothing depends on it:
`game_setup.generated.cpp` is the stamp of the schema generation (`cmake/OlyGame.cmake`), so a commit written there would
regenerate the schema and recompile the game after each engine commit.

The commit is read with git when CMake configures, with a mark when the tree has uncommitted changes, and is `unknown` when
git cannot tell (no `.git`, or a checkout owned by another user in a container). `oly package` always configures, so the
value is current in a package.

### 5.4 The host in a distribution

All of it is in `native_host`, through `runGame`, and only when the build information says distribution. A game that drives
`run` by hand gets none of it unless it calls the crash handler itself, which is public **[author decision]**.

- **Assets.** A relative `assetRoot` is resolved against the executable's folder (`SDL_GetBasePath`) instead of the working
  folder **[proposal, agreed]**. An absolute one is kept. In development nothing changes.
- **Hot reload off.** `assetPollMilliseconds` becomes 0: a player's files do not change while the game runs **[author
  decision]**.
- **No console on Windows** **[proposal, agreed]**. The game's target gets `WIN32_EXECUTABLE` in a distribution.
- **An escaped exception is shown.** Where `runGame` prints `what()` today, it also opens an SDL message box with the game's
  name and the message **[proposal, agreed]**. Not with `--frames`, which is for automated runs that nobody can click
  **[author decision]**.

### 5.5 The crash log

- **What it catches.** On Linux the fatal signals (`SIGSEGV`, `SIGBUS`, `SIGFPE`, `SIGILL`, `SIGABRT`); on Windows the
  unhandled exception filter, plus `abort`. `std::terminate` arrives through `abort`. It works on any thread of the process.
  After the log is written the process ends as it would have without the handler, so the system's own report still happens.
- **What it does not catch.** A contract violation that corrupts state without crashing, since asserts are off; a process
  killed from outside; a stack overflow on a pool thread **[author decision: accepted limit]**. A `std::exception` that
  `runGame` catches is not a crash: it gets the message box.
- **Where.** `crash-<date and time>.log` beside the executable **[user decision]**, or in the user's data folder
  (`SDL_GetPrefPath`) when the executable's folder cannot be written **[proposal, agreed]**. The folder is chosen when the
  handler is installed, since a crashed process cannot safely ask for it.
- **What it holds.** Plain text: game name and version, engine version and commit, platform, date, the signal or exception
  code with its address, the thread, and one line per frame with the module and the offset from the module's base. Offsets,
  not addresses, because the system loads the game at a different base each run. It also holds an identifier of the
  executable (a build id) that the symbols folder repeats. It holds no user name, environment variable or command line.
- **How.** The handler allocates nothing and takes no lock, as far as the system's stack walk allows; what that walk needs
  is loaded at install. A crash inside the handler ends the process instead of looping.

### 5.6 Symbols and the Linux runtime

- A distribution compiles the whole build, the engine's libraries, the plugins and SDL3 included, with the flags of
  `--release` plus debug information, so a frame inside the engine also gets its file and line **[author decision]**. Then it
  splits it: the executable is stripped, and the debug information goes to the symbols folder under the build id. `-g` does
  not change the generated code, and gate 1 checks the result. `oly build --release` gets no `-g`.
- On Linux a distribution links `libstdc++` and `libgcc` statically **[proposal, agreed]**, so the player needs only the
  system's C library. On Windows every build path, host MinGW included, ends with an executable that loads no MinGW library.
- The package's minimum glibc is measured from the symbol versions the executable asks for, and written in `limits.md`
  **[proposal, agreed]**. It may be below 2.41, since a binary asks only for the versions of the symbols it uses
  **[hypothesis]**. The build image does not change in 7b.

### 5.7 `oly symbolize`

```
oly symbolize <crash.log> [--symbols <folder>] [--docker|--host]
```

Prints the log with each frame of the game's module followed by its function, file and line **[proposal, agreed]**. Frames
of other modules stay as they are. Without `--symbols` it finds the folder in `dist/` from the name, version, platform and
build id in the log. It reads both platforms' logs where the matching `addr2line` exists. It exits with 1, naming the build
id it needs, when there are no symbols of that build: a wrong line is worse than none **[author decision]**.

### 5.8 The Enxame

- `oly.env` gains `OLY_GAME_VERSION`. `inspector_imgui`, and `profiler` as 7a leaves it, move to `DEV_PLUGINS`.
- `frame_report.cpp`, and whatever 7a adds for `--trace`, compile with `OLY_DEV_PLUGINS=0`. `--frame-report` keeps working,
  ordered after `Render`; `--trace` answers that this build has no profiler and exits with 64 **[author decision]**.
- 7a's plan also installs `profiler` in the web target and reaches it from `native/headless.cpp`, which both targets compile:
  the `#if` covers that file, and the web target keeps `OLY_DEV_PLUGINS=1`.
- Its generated asset folder is declared as §5.2 says. Its own asset path (`--assets`, or the folder of `argv[0]`) stays, so
  it does not exercise §5.4's `assetRoot`; gate 5 does.

## 6. Documentation

- A how-to, "Package a game": version, development plugins, assets, the command, testing the package, reading a crash log.
- `docs/reference/cli.md` (`package`, `symbolize`), `errors.md`, `native-host.md`, `game-template.md`, and the reference of
  `oly_add_game`.
- `docs/explanation/architecture/publishing.md`, section "Game builds are `Debug`", and the row of the same name in
  `decisions.md`: shipping now has its own build. New rows for the decisions of §4.
- `docs/reference/limits.md`: the minimum glibc, what the crash log does not catch, desktop only. The phase 7 rows become
  "prebuilt engine | 7c" and "MSVC | 7d".
- `CHANGELOG.md` `## Unreleased`.

## 7. Gate

1. **Row 16, release half.** The executable inside the packaged Enxame runs S1 to S8 and S8w headless, with the same
   scenario, size, steps and threads as the `--release` build, and each world hash is equal. S4 has no hash of its own and
   passes when both worlds restore like the saved ones. On Linux, and for the Windows package under Wine.
2. **It starts elsewhere.** The zip is extracted outside the repository and started from another working folder. On Linux in
   the container, with `SDL_VIDEO_DRIVER=offscreen` and `--frames`, and it loads its assets. By hand on Windows, from
   Explorer: the window opens with no console, the sprites are drawn, and the machine needs no MinGW.
3. **Nothing of development inside.** The packaged executable has no inspector, profiler or Dear ImGui in it, checked
   against the symbols folder. The executable itself has no debug information.
4. **The crash log.** Automated on Linux and under Wine: a test game crashes on the main thread and on a pool thread, the
   log has the fields of §5.5, and `oly symbolize` names the function that crashed. With the executable's folder read-only
   the log goes to the data folder. Without symbols of that build, `symbolize` refuses; after a second package of the same
   version, it still reads a log of the first.
5. **The template and `assetRoot`.** The consumer test creates a game, adds an asset that the game loads through the default
   `assetRoot`, packages it and runs the package from another working folder: the asset loads. A configure with a plugin in both
   lists fails, and so does one with a `PLUGINS` entry that depends on a development plugin.
6. **Nothing else moved.** The existing suites pass, `essentials3d` and the WASM ones included; the Enxame's hashes in the
   `Debug` and `--release` builds are unchanged.

## 8. Risks

| Risk | Effect | Owner |
|---|---|---|
| `libstdc++` static in the game, dynamic in the Vulkan driver it loads | two copies in one process may clash | gate 2 runs over Mesa's software driver; a real GPU on Linux is checked by hand if one is available |
| The stack walk in a signal handler is not async-signal-safe | a crash inside the allocator may deadlock or lose the log | loaded at install; a crash in the handler ends the process; accepted |
| MinGW's split debug information, read by `addr2line` | lines missing on Windows **[hypothesis: it works]** | gate 4; the fallback is to keep the unstripped executable as the symbols |
| Glibc 2.41 | the package does not open on common distributions | measured and documented; an older build base is a later decision |
| 7a is not finished | the Enxame's plugin list and `--trace` may change | 7b starts after 7a closes |

## 9. Left to the builder

- The names and signatures of the build information, the crash handler, the asset call and the CMake install rules.
- The log's exact format, the file split in `native_host`, how each platform walks the stack.
- How the gate of the Enxame is scripted, and how the test game of gate 4 crashes.
- The test cases, through the `add-test-case` skill.

## 10. Phase 7 after 7b

Decided in this conversation **[user decision]**; each gets its own brainstorm, spec and plan.

- **7c — a prebuilt engine for developers.** A game developer receives compiled libraries and the public headers, not the
  `.cpp` files. The headers stay visible, the templates of the ECS among them. The repository `esliph/oly`, public and MIT
  today, becomes private. This reopens the decision of `2026-11-17-publishing-design.md` against prebuilt libraries. Open for
  its brainstorm: the new license, where releases and images are published, the variants (platform, Debug and Release, web),
  the compiler versions accepted, local mode, and whether a package's symbols may name the engine's internals.
- **7d — MSVC.** What §9 of the 7a design called 7c: clang-cl against the MSVC headers and libraries, in Docker, checked by
  hand on Windows. It adds a variant to 7c and its symbol format to this phase's rules.
