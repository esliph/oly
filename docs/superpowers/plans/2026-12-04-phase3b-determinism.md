# Phase 3b — determinism across environments Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** S5's `World` hash after 10 000 steps is equal on 1 thread and on 8 threads on `native`, and on `web` on one
thread (row 3).

**Architecture:** Every target that goes through `oly_warnings` (the engine's modules, the plugins, the games) compiles
with `-ffp-contract=off`. The Enxame gains two native tests of S5 over its full 10 000 steps and a `--hash-trace` option
that writes the hash of every step. Under Emscripten, the Enxame's `game.cmake` builds a simulation-only target,
`enxame_s5`, from `native/*.cpp` and a `web/main.cpp`, run in Node by a small runner; a game script builds it in the
`wasm` container and runs its tests, which check the same hash as `native`.

**Tech Stack:** C++20, CMake ≥ 3.25, GCC 14, Emscripten 3.1.74, Node, POSIX sh, Docker through `./spur`.

**Spec:** `docs/superpowers/specs/2026-12-04-phase3b-determinism-design.md` (called *the design*), with
`docs/superpowers/specs/2026-12-03-phase3-jobs-determinism-design.md` §5.5, §6 and §8 (called *the phase 3 spec*). Read
both before any task.

## Decisions this plan adds to the design

**[author decision]** unless marked otherwise.

- **Where the flag lives.** `oly_warnings` (`cmake/OlyWarnings.cmake`) adds `-ffp-contract=off`. It is the one function
  every engine module, plugin (`cmake/OlyPlugin.cmake:136`), game (`cmake/OlyGame.cmake`) and Enxame library already
  calls, so no target is left out. A global `add_compile_options` would not reach a game that fetched the engine (the
  same reason `OlyGame.cmake` repeats `ALLOW_MEMORY_GROWTH`).
- **How the web run starts.** The design said the web target exports an `extern "C"` function that returns the hash.
  This plan uses a `main` instead: `web/main.cpp` calls the same `parseCommandLine` and `runHeadless` as
  `desktop/main.cpp`, so the web run takes the same arguments, writes the same JSON through `-sNODERAWFS=1`, and the
  existing `tests/check_hash.cmake` checks it unchanged. Nothing else of the design changes.
- **The S5 size** is 2 000, its only frozen size (`native/workloads/s5_replay.hpp`). Its frozen run is already 10 000
  steps (`S5Run{0, 10000}`), so the tests pass no `--steps`.
- **The native value is written in `game.cmake`** once, as `enxameS5Hash`, and both the native and the web tests read it.
  The web build runs no native binary.
- `enxame.replay_determinism` (2 500 steps, two runs) stays: it checks that two runs of one build agree, which the new
  tests do not.

## Global Constraints

- Toolchain only in Docker, through `./spur`; no C++ compiler on the host (`CLAUDE.md`).
- The engine never names `games/` (roadmap rule; `CLAUDE.md`). Every file this plan creates under `engine/`, `cmake/`,
  `plugins/` or `tools/` stays free of the name `enxame`.
- No recorded `enxame.hash.*`, `enxame.save.*`, `enxame.waves.*` or `enxame.replay_determinism` value changes (roadmap
  rule 7). If one does after Task 2, stop: the design's §2 inference is wrong, and the user decides.
- An engine-owned math function enters only if a libm call is the cause of a `web` divergence (phase 3 spec §5.5).
- A public build change updates `docs/` and `CHANGELOG.md` `## Unreleased` in the same commit (`CLAUDE.md`).
- Code style: `docs/reference/contributor/code-style.md`; `./spur format <files>` formats C++.

## Review Focus

- A web run that fails (bad arguments, an assert) must fail its test: the Node runner returns the program's exit code,
  not 0. Pinned by `enxame.web.usage.missing_out` (Task 3).
- `--hash-trace` must not change the run: the hash at the end equals the one without the option. Pinned by
  `enxame.hash_trace` (Task 2).
- A trace on 8 threads must equal the trace on 1 thread line by line, or the tool cannot name a diverging step. Pinned by
  `enxame.hash_trace_threads8` (Task 2).
- A stale web build directory must not hide a missing flag: the script checks the link and compile lines of a fresh
  configure (Task 3, Step 5).
- `-ffp-contract=off` must reach a game fetched as a subproject, not only the engine's own targets: checked on the
  Enxame's compile lines, which come from a fetched engine (Task 1, Step 4).

---

### Task 1: S5 over 10 000 steps on `native`, and no contraction

**Files:**
- Modify: `games/enxame/cmake/game.cmake` (the `enxame_check_hash` calls)
- Modify: `cmake/OlyWarnings.cmake:2-8`
- Modify: `docs/reference/contributor/repository.md:106`, `docs/explanation/architecture/publishing.md:153`,
  `docs/explanation/architecture/decisions.md` (one row), `CHANGELOG.md` (`## Unreleased`, `### Breaking`)

**Interfaces:**
- Produces: the CMake variable `enxameS5Hash` in `game.cmake` (a `0x%016llx` string), read by Task 3.

- [ ] **Step 1: Record the S5 hash on the current code, before any other change.** Build and run the Enxame on `HEAD`:

```bash
./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'
./spur dev sh -c 'cd games/enxame && build/cmake-docker/games/enxame --headless --scenario S5 --size 2000 --threads 1 --commit test --out build/s5_threads1.json && build/cmake-docker/games/enxame --headless --scenario S5 --size 2000 --threads 8 --commit test --out build/s5_threads8.json && cat build/s5_threads1.json build/s5_threads8.json'
```

Expected: every test passes, and both files hold the same `measures.worldHash`. Write it down as `<S5_HASH>`. If the two
differ, stop: 3a left a thread-count dependency, which is a bug to fix before this plan.

- [ ] **Step 2: Add the tests.** In `game.cmake`, before the `enxame_check_hash` calls:

```cmake
# S5's frozen run: 2 000 enemies over 10 000 steps. The web build checks the same value (row 3).
set(enxameS5Hash <S5_HASH>)
```

and, with the other calls:

```cmake
enxame_check_hash(S5 S5 ${enxameS5Hash} --headless --scenario S5 --size 2000 --threads 1 --commit test)
enxame_check_hash(S5_threads8 S5 ${enxameS5Hash} --headless --scenario S5 --size 2000 --threads 8 --commit test)
```

If either test runs past ctest's default 1 500 s timeout in the Debug build, set its `TIMEOUT` property to twice the
measured time and say so in the commit message.

- [ ] **Step 3: Turn contraction off.** In `oly_warnings`, after the warning options:

```cmake
  # Same floating-point bits on every compiler and environment: no fused multiply-add the source did not write.
  target_compile_options(${target} PRIVATE -ffp-contract=off)
```

- [ ] **Step 4: Check that the flag reaches every kind of target.**

```bash
./spur dev sh -c 'cd games/enxame && rm -rf build/cmake-docker && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly build && cmake --build build/cmake-docker --clean-first --verbose > build/verbose.log 2>&1'
```

Expected: `games/enxame/build/verbose.log` has `-ffp-contract=off` on the compile line of a file of
`engine/runtime/ecs`, of `plugins/physics2d`, of `games/enxame/native` and of `games/enxame/core`.

- [ ] **Step 5: Run every suite that compiles through `oly_warnings`.**

```bash
./spur test
./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'
./spur games-test
./spur native-games-test
./spur windows-test
./spur consumer-test
```

Expected: all pass, `enxame.hash.S5` and `enxame.hash.S5_threads8` included, with no recorded value changed (Global
Constraints).

- [ ] **Step 6: Document.**
  - `repository.md:106`: the row becomes "warnings, no floating-point contraction and Emscripten settings".
  - `publishing.md:153`: `oly_warnings` also applies `-ffp-contract=off` to the game target.
  - `decisions.md`: a row "Floating-point contraction is off on every target", why: the same input gives the same bits
    on GCC, Clang and Emscripten, and on a preset with `-mfma`; consequence: a game built with `-mfma` loses fused
    multiply-adds it did not write.
  - `CHANGELOG.md`, `## Unreleased`, `### Breaking`: "Every target built with `oly_warnings` (engine, plugins, games)
    compiles with `-ffp-contract=off`: a build with FMA instructions no longer fuses `a * b + c`, so its floating-point
    results can change by the last bit ([Publishing](docs/explanation/architecture/publishing.md))."

- [ ] **Step 7: Commit.**

```bash
git add cmake/OlyWarnings.cmake games/enxame/cmake/game.cmake docs/reference/contributor/repository.md docs/explanation/architecture/publishing.md docs/explanation/architecture/decisions.md CHANGELOG.md
git commit -m "build(cmake): compile every target without floating-point contraction, and check S5 over 10 000 steps"
```

### Task 2: the hash of every step

**Files:**
- Modify: `games/enxame/native/command_line.hpp`, `games/enxame/native/command_line.cpp` (the option and the usage
  line at `:11`)
- Modify: `games/enxame/native/headless.cpp` (the step loop around `:471`)
- Create: `games/enxame/tests/check_hash_trace.cmake`
- Modify: `games/enxame/cmake/game.cmake`

**Interfaces:**
- Produces: `--hash-trace <file>` on the command line; `LaunchOptions::hashTrace` (`std::optional<std::string>`). The
  file has one line per step, `<step> 0x<16 hex digits>\n`, steps counted from 1, the hash being `worldHash(world)`
  after that step. Task 3 compares two such files.

- [ ] **Step 1: Write the failing tests.** `check_hash_trace.cmake` runs `COMMAND` with `--hash-trace ${TRACE}` and
  `--out ${OUT}`, requires exit 0, reads `TRACE`, and fails unless it has exactly `STEPS` lines, line *k* starts with
  `k `, and the last line's hash equals `measures.worldHash` in `OUT`. With `REFERENCE` set, it also fails unless
  `TRACE` equals the file `REFERENCE` byte for byte. In `game.cmake`:

```cmake
add_test(NAME enxame.hash_trace
  COMMAND ${CMAKE_COMMAND} "-DCOMMAND=$<TARGET_FILE:enxame>;--headless;--scenario;S5;--size;2000;--steps;300;--threads;1;--commit;test"
          -DTRACE=${CMAKE_CURRENT_BINARY_DIR}/trace_threads1.txt -DOUT=${CMAKE_CURRENT_BINARY_DIR}/trace_threads1.json -DSTEPS=300
          -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_hash_trace.cmake)

add_test(NAME enxame.hash_trace_threads8
  COMMAND ${CMAKE_COMMAND} "-DCOMMAND=$<TARGET_FILE:enxame>;--headless;--scenario;S5;--size;2000;--steps;300;--threads;8;--commit;test"
          -DTRACE=${CMAKE_CURRENT_BINARY_DIR}/trace_threads8.txt -DOUT=${CMAKE_CURRENT_BINARY_DIR}/trace_threads8.json -DSTEPS=300
          -DREFERENCE=${CMAKE_CURRENT_BINARY_DIR}/trace_threads1.txt
          -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_hash_trace.cmake)
set_tests_properties(enxame.hash_trace_threads8 PROPERTIES DEPENDS enxame.hash_trace)
```

300 steps pass S5's first click (step 100) and the second (step 300). Add a usage case:

```cmake
enxame_expect_exit(hash_trace_needs_a_file 64 "--hash-trace needs a file" --headless --scenario S5 --size 2000 --commit test --out @OUT@ --hash-trace)
```

- [ ] **Step 2: Run them and see them fail.** The Enxame command of Task 1, Step 5. Expected: the three new tests fail
  (`unknown argument --hash-trace` or a missing file).

- [ ] **Step 3: Implement.** `parseCommandLine` accepts `--hash-trace <file>` like `--out`, and refuses it with no value
  (`--hash-trace needs a file`). `runHeadless` opens the file before the first step when the option is set and, after
  each step, writes the line above. The hash is computed only when the option is set, so a run without it times the same
  work as before. Opening a file that fails is exit 1 with the path in the message.

- [ ] **Step 4: Run the Enxame tests.** Expected: all pass, the three new ones included.

- [ ] **Step 5: Commit.**

```bash
./spur format games/enxame/native/command_line.hpp games/enxame/native/command_line.cpp games/enxame/native/headless.cpp
git add games/enxame/native/command_line.hpp games/enxame/native/command_line.cpp games/enxame/native/headless.cpp games/enxame/tests/check_hash_trace.cmake games/enxame/cmake/game.cmake
git commit -m "feat(enxame): write the world hash of every step with --hash-trace"
```

### Task 3: S5 on `web`

**Files:**
- Modify: `games/enxame/cmake/game.cmake` (split by environment)
- Create: `games/enxame/web/main.cpp`, `games/enxame/web/run.mjs`, `games/enxame/web/s5.sh`,
  `games/enxame/web/inside.sh`

**Interfaces:**
- Consumes: `enxameS5Hash` (Task 1); `--hash-trace` (Task 2); `enxame::parseCommandLine`, `enxame::runHeadless`
  (`native/command_line.hpp`, `native/headless.hpp`).
- Produces: the target `enxame_s5` (an ES6 module `games/enxame_s5.mjs` with its `.wasm`); the tests `enxame.web.hash.S5`
  and `enxame.web.usage.missing_out`; the host command `sh games/enxame/web/s5.sh`.

- [ ] **Step 1: Split `game.cmake` by environment.** At the top, `oly_environment(enxameEnvironment)`. What is there
  today stays the `native` branch. The `web` branch declares `enxame_core`, `add_subdirectory(plugins/waves)` and
  `add_subdirectory(plugins/railgun)` as today, then:

```cmake
  file(GLOB simulationSources CONFIGURE_DEPENDS native/*.cpp web/*.cpp)

  oly_add_game(enxame_s5
    ENVIRONMENT web
    DIMENSION 2d
    SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/enxame.oly
    SOURCES ${simulationSources}
    DEPENDS ecs app input
    PLUGINS physics2d camera2d waves railgun)
  target_include_directories(enxame_s5 PRIVATE native native/workloads)
  target_link_libraries(enxame_s5 PRIVATE enxame_core)
  # The run reads its arguments and writes its JSON on the real file system, and its exit code reaches Node.
  target_link_options(enxame_s5 PRIVATE -sNODERAWFS=1 -sEXIT_RUNTIME=1)
```

`enxameS5Hash` is set before the branch, so both read it. The `web` branch has the tests of Step 3 and no other: the
other scenarios, the usage cases, the save tests and the unit tests stay `native` only.

- [ ] **Step 2: Write `web/main.cpp` and `web/run.mjs`.** `main.cpp` is `desktop/main.cpp` without `--list`'s window
  path, `native_host` and `window_game.hpp`: it parses the command line, refuses a run that is not `--headless` with exit
  64 and `the web build runs only --headless`, and returns `enxame::runHeadless(*options)`. `run.mjs` takes the module
  path and the program's arguments:

```js
const [modulePath, ...programArguments] = process.argv.slice(2);
const { default: createModule } = await import(modulePath);

await createModule({
  arguments: programArguments,
  onExit: (code) => {
    process.exitCode = code;
  },
});
```

- [ ] **Step 3: The web tests.** In the `web` branch:

```cmake
  set(webModule ${CMAKE_BINARY_DIR}/games/enxame_s5.mjs)
  set(webRun ${OLY_NODE};${CMAKE_CURRENT_SOURCE_DIR}/web/run.mjs;${webModule})
  set(out ${CMAKE_CURRENT_BINARY_DIR}/hash_web_S5.json)

  add_test(NAME enxame.web.hash.S5
    COMMAND ${CMAKE_COMMAND} "-DCOMMAND=${webRun};--headless;--scenario;S5;--size;2000;--threads;1;--commit;test;--out;${out}" -DOUT=${out} -DSCENARIO=S5 -DHASH=${enxameS5Hash}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_hash.cmake)

  add_test(NAME enxame.web.usage.missing_out
    COMMAND ${CMAKE_COMMAND} "-DCOMMAND=${webRun};--headless;--scenario;S5;--size;2000;--commit;test" -DEXIT_CODE=64 "-DTEXT=needs --out"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_exit.cmake)
```

If `check_hash.cmake`'s `OUTPUT_QUIET` hides why a web run failed, the message already carries stderr; no change.

- [ ] **Step 4: Write the scripts.** `s5.sh` runs on the host from the repository root, like `compare/compare.sh`:
  `./spur schema-tool`, then `./spur wasm sh games/enxame/web/inside.sh`. `inside.sh` runs in the `wasm` container at
  `/app`: it removes and configures `games/enxame/build/web-s5` with the Emscripten toolchain file
  (`/emsdk/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake`), `-DCMAKE_BUILD_TYPE=Release`,
  `-DFETCHCONTENT_SOURCE_DIR_OLY=/app` and `-DOLY_SCHEMA_TOOL=/app/build/schema-tool/bin/oly-schema` (as `subproject-web`
  does, `Spurfile:342-356`), builds `enxame_s5` with `--verbose` into `build.log`, and runs `ctest -R '^enxame\.web\.'
  --output-on-failure`. Both scripts are POSIX sh with `set -eu`.

When `enxame.web.hash.S5` fails, `inside.sh` writes the web trace of S5 (`--hash-trace`, 10 000 steps) and prints the
first line that differs from a native trace given in `ENXAME_NATIVE_TRACE`, or, when that variable is unset, says how to
make one (the Task 2 option on the native binary, `--threads 1`). The script never builds native code.

- [ ] **Step 5: Check the flags of the web build.** `inside.sh` fails unless `build.log` holds `-ffp-contract=off` on the
  compile line of `games/enxame/native/horde.cpp` and `-sNODERAWFS=1` on the link line of `enxame_s5`.

- [ ] **Step 6: Run it.**

```bash
sh games/enxame/web/s5.sh
```

Expected: `enxame.web.hash.S5` and `enxame.web.usage.missing_out` pass. If the hash differs: make the native trace,
rerun with `ENXAME_NATIVE_TRACE` set, find the first diverging step, and fix the cause it shows (phase 3 spec §5.5).
Each fix is its own commit with a test that fails before it; the plan resumes at this step.

- [ ] **Step 7: The native build is unchanged.** Run the Enxame command of Task 1, Step 5. Expected: all pass.

- [ ] **Step 8: Commit.**

```bash
./spur format games/enxame/web/main.cpp
git add games/enxame/cmake/game.cmake games/enxame/web
git commit -m "feat(enxame): run S5 on web in Node and check the native hash"
```

### Task 4: record row 3

**Files:**
- Modify: `docs/reference/benchmarks/enxame/README.md` (section `## Phase 3 (partial)`)

- [ ] **Step 1: Write the row.** Under the phase 3 section, a line: "**Row 3: S5's `World` hash after 10 000 steps is
  `<S5_HASH>` on `native` on 1 and 8 threads (`enxame.hash.S5`, `enxame.hash.S5_threads8`) and on `web` in Node on one
  thread (`enxame.web.hash.S5`, run by `sh games/enxame/web/s5.sh`).**" Add one line on what Task 3, Step 6 found: equal
  at the first run, or the cause that was fixed and its commit.

- [ ] **Step 2: Check the links and the format.**

```bash
./spur format-check
./spur dev sh -c 'cd /app && ctest --test-dir build/debug-asan -R "oly.lint" --output-on-failure'
```

Expected: both pass (use the build directory `./spur test` left; the lints are `oly.lint.boundaries` and
`oly.lint.links`).

- [ ] **Step 3: Commit.**

```bash
git add docs/reference/benchmarks/enxame/README.md
git commit -m "docs(phase3): record row 3"
```

## Not in this plan

- Plan 3a's open steps (the S1 curve at 1, 2, 4 and 8 threads, and the comparison on one thread, Task 8 steps 5 and 6
  of `2026-12-03-phase3a-jobs.md`) stay where 3a left them.
- No change touches `table`, `archetype`, `query*`, `command_buffer` or `world`, so the `spec-conformance-reviewer` and
  `perf-reviewer` agents are not required; a whole-branch review closes the plan.
