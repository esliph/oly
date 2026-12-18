# Local Build Loop Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Testing one module after an edit answers in seconds, and the full `./spur test` in a few minutes.

**Architecture:** The trees of `dev` (new preset) and `debug-asan` move to Docker volumes named after the checkout, and both build with Ninja. CMake groups the test executables in one target per module. `./spur check` builds that target and runs only its tests; ctest runs 6 tests at a time.

**Tech Stack:** POSIX sh (`Spurfile`), Docker Compose, CMake presets, Ninja, lld, ctest.

**Spec:** `docs/superpowers/specs/2026-12-17-local-build-loop-design.md`.

## Global Constraints

- Toolchain only through `./spur` from Git Bash. No engine code changes.
- `debug-asan` stays the default of `./spur test` and the build of CI, with the default linker.
- Volume names: `oly-build-<key>-dev` and `oly-build-<key>-debug-asan`; `<key>` is `OLY_CHECKOUT`, or `default` when unset.
- ccache stays in `build/.ccache`. `release`, `wasm*`, `windows*` and the staged release stay in `./build`.
- Parallel ctest default: 6 in the `dev` and `wasm` images, none in `windows`. A host value wins.
- Text in files and commits is in English. Comments only for a why the code cannot say.
- Blank lines separate steps. A multi-line `if`, `for` or `case` has one before and one after.
- No `CHANGELOG.md` entry: a game does not see this change (`docs-style.md`, "The changelog").

## Differences from the spec (approved)

- **Configured check.** The spec configures when `CMakeCache.txt` is missing. CMake writes that file even when the first configure fails, so `check` would stay broken. The plan looks for `build.ninja` or `Makefile` instead.
- **`check app negative_compile`.** The spec's rule builds `app_negative_compile`, which does not exist. The plan adds an empty target with that name.
- **Test count.** The plan adds one ctest test, `oly.spurfile`, so the full run has the old count plus 1.

## Review Focus

1. The first configure fails (no network for doctest): the next `./spur check` configures again. Task 4.
2. The same checkout opened as `/c/dev` and `/c/DEV`: same volumes, no second full build. Task 1.
3. A wrong module, a wrong suite or no argument: fails with a clear exit code, never "0 tests, passed". Task 4.
4. `./spur clean` with no volumes: succeeds. While a build uses them: fails and shows Docker's message. Task 1.
5. `CTEST_PARALLEL_LEVEL=1 ./spur test`: the host value wins over 6. Task 4.

## Files

- `Spurfile`: checkout key, `clean`, `check`, parallel default.
- `docker-compose.yaml`: the two volumes. `Dockerfile`: `ninja-build`, `lld`. `CMakePresets.json`: `dev`, Ninja.
- `cmake/OlyModule.cmake`: one target per module. Module `tests/CMakeLists.txt`: label `slow`, `capi_foreign_client`.
- `tools/test_spurfile.sh` (new): tests the tasks with stub `docker`, `cmake` and `ctest`. `CMakeLists.txt` registers it.

---

### Task 1: One pair of volumes per checkout

**Files:** modify `Spurfile`, `docker-compose.yaml`, `CMakeLists.txt`; create `tools/test_spurfile.sh`.

**Interfaces:**
- `_checkout_key`: prints the `cksum` number of `pwd -P`. Where `cygpath` exists, it first applies `cygpath -m` and lowercases, because Windows paths ignore case.
- `_in` exports `OLY_CHECKOUT` before `docker compose`. New host task: `clean`.
- Test helpers for Task 4: `run_task <directory> <task> [args...]` sets `$status`; stubs write to `$DOCKER_LOG`, `$CMAKE_LOG` and `$CTEST_LOG`; `check`, `exit_is` and `finish` follow `tools/oly/tests/assert.sh`.

- [ ] **Step 1:** Record the current test count: `./spur configure`, then `./spur dev ctest --preset debug-asan -N | tail -1`.
- [ ] **Step 2:** Write `tools/test_spurfile.sh`. It copies `spur` and `Spurfile` into temporary directories and runs the host tasks with `OLY_TOOLCHAIN` unset. The `docker` stub logs `$* | checkout=$OLY_CHECKOUT`. `key_of <directory>` runs `./spur dev true` there and prints the logged key.

```sh
check "two checkouts have different keys" [ "$(key_of "$work/one")" != "$(key_of "$work/two")" ]
check "one checkout keeps its key" [ "$(key_of "$work/one")" = "$(key_of "$work/one")" ]
check "on Windows the case of the path does not change the key" [ "$(windows_key_of "$work/case")" = "$(windows_key_of "$work/CASE")" ]

key=$(key_of "$work/one")
: > "$DOCKER_LOG"
run_task "$work/one" clean

check "clean succeeds" exit_is 0
check "clean removes only the volumes of this checkout" docker_line_has "volume rm -f oly-build-$key-dev oly-build-$key-debug-asan"
```

`windows_key_of` is `key_of` with a stub `cygpath` on the `PATH` that prints its last argument. Add a case where the `docker` stub exits 1: `clean` exits with a non-zero code.

- [ ] **Step 3:** Register it in the root `CMakeLists.txt` as `oly.spurfile`, only with `OLY_BUILD_TESTS`, at top level, and not when cross-compiling.
- [ ] **Step 4:** Run `./spur dev sh tools/test_spurfile.sh`. Expected: FAIL on the keys and on `clean`.
- [ ] **Step 5:** Implement `_checkout_key`, the export in `_in`, and `clean`. Inside a container, `clean` exits with 64.
- [ ] **Step 6:** In `docker-compose.yaml`, add the volumes `build-dev` and `build-debug-asan`, with `name: oly-build-${OLY_CHECKOUT:-default}-dev` and `-debug-asan`. Mount them at `/app/build/dev` and `/app/build/debug-asan`, after `./build`, in `build`, `run`, `dev` and `perf`.
- [ ] **Step 7:** Run the script again. Expected: every line `ok`. Then `./spur dev true` and `docker volume ls`: both volumes exist. Then `./spur clean`: both are gone, and a second `./spur clean` exits 0.
- [ ] **Step 8:** Commit: `build: keep the dev and debug-asan trees in a volume per checkout`.

### Task 2: Ninja, lld and the `dev` preset

**Files:** modify `Dockerfile`, `CMakePresets.json`.

**Interfaces:** produces the configure, build and test presets `dev`, used by Task 4.

- [ ] **Step 1:** Add `ninja-build` and `lld` to the `apt-get install` line of `Dockerfile`. Run `./spur images dev`, then `./spur dev sh -c 'ninja --version && ld.lld --version'`. Expected: Ninja 1.12 and LLD 19.
- [ ] **Step 2:** Add the preset `dev`: inherits `base`, `"generator": "Ninja"`, `CMAKE_BUILD_TYPE=Debug`, `OLY_SANITIZE=OFF`, `OLY_BUILD_TESTS=ON`, `OLY_BUILD_BENCH=OFF`, `CMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld`. Its test preset has `outputOnFailure`, like the others.
- [ ] **Step 3:** Add `"generator": "Ninja"` to `debug-asan`. `native-games` inherits it; the others do not change.
- [ ] **Step 4:** Run `./spur clean` and delete `build/native-games` if it exists, because CMake refuses a tree of another generator.
- [ ] **Step 5:** Run `PRESET=dev ./spur test`, `./spur test` and `./spur native-games-test`. Expected: all pass, and `./spur test` runs the count of Task 1 plus 1.
- [ ] **Step 6:** Commit: `build: add the dev preset and build debug-asan with Ninja`.

### Task 3: One target per module and the label `slow`

**Files:** modify `cmake/OlyModule.cmake` and the `tests/CMakeLists.txt` of `capi`, `app`, `ecs` and `physics2d`.

**Interfaces:**
- `oly_add_to_module_tests(<module> <target>)`: creates the custom target `oly_tests_<module>` on first use and makes it depend on `<target>`.
- Produces `oly_tests_<module>`, `app_negative_compile` and the ctest label `slow`.

- [ ] **Step 1:** Run `./spur dev cmake --build --preset dev --target oly_tests_capi`. Expected: FAIL, unknown target.
- [ ] **Step 2:** Implement the helper. Call it from `oly_add_test`, from `oly_add_contract_death` (after the return for asserts off) and for `capi_foreign_client`.
- [ ] **Step 3:** Set `LABELS slow` on `ecs.fuzz_vs_model`, `physics2d.determinism` and, inside `oly_add_negative_compile`, on each case. Add the custom target `app_negative_compile`, which depends on `oly_app`.
- [ ] **Step 4:** Run `./spur dev ctest --preset dev -N -L '^slow$'` after a configure. Expected: 7 tests (2 suites and 5 negative cases).
- [ ] **Step 5:** Build `oly_tests_capi`. Expected: `capi_c_api`, `capi_engine_api`, `capi_contract_death` and `capi_foreign_client` are up to date in `build/dev/tests`.
- [ ] **Step 6:** Commit: `build: group the tests of a module in one target and label the slow ones`.

### Task 4: `./spur check` and parallel ctest

**Files:** modify `Spurfile`, `tools/test_spurfile.sh`.

**Interfaces:**
- `check <module> [suite]`, preset `${PRESET:-dev}`.
- `_is_configured <preset>`: true when `build/<preset>` has `build.ninja` or `Makefile`.
- `_default_ctest_parallelism <preset>`: exports `CTEST_PARALLEL_LEVEL=${CTEST_PARALLEL_LEVEL:-6}` unless `_image_for` gives `windows`.

- [ ] **Step 1:** Add the cases. They run with `OLY_TOOLCHAIN=dev` and stub `cmake` and `ctest`; the `ctest` stub logs `$* | parallel=$CTEST_PARALLEL_LEVEL`.

```sh
run_task "$work/one" check
check "check without a module is a usage error" exit_is 64

run_task "$work/one" check ecs
check "a new tree is configured" cmake_line_has "--preset dev"
check "a module builds its target" cmake_line_has "--build --preset dev -j 6 --target oly_tests_ecs"
check "a module skips the slow tests" ctest_line_has "--preset dev --no-tests=error -R ^ecs\\. -LE ^slow\$ | parallel=6"

run_task "$work/one" check ecs fuzz_vs_model
check "a suite builds its executable" cmake_line_has "--target ecs_fuzz_vs_model"
check "a suite runs even when it is slow" ctest_line_has "--no-tests=error -R ^ecs\\.fuzz_vs_model(\\.|\$) | parallel=6"
```

Also cover:
  - three arguments exit with 64;
  - a tree with only `CMakeCache.txt` is configured again, and one with `build.ninja` is not;
  - a failed build does not reach ctest;
  - `CTEST_PARALLEL_LEVEL=1` reaches ctest as 1, in `check` and in `test`;
  - `PRESET=windows` with `OLY_TOOLCHAIN=windows` leaves it unset.

- [ ] **Step 2:** Run `./spur dev sh tools/test_spurfile.sh`. Expected: FAIL on the new cases.
- [ ] **Step 3:** Implement the two helpers and `check`, with its `##` help next to `test`. Check the arguments before `_in`, so an error starts no container. Configure through `spur configure`. Call the parallel default in `test` too.
- [ ] **Step 4:** Run the script again. Expected: every line `ok`.
- [ ] **Step 5:** Run `./spur check` for every module that `ctest --preset dev -N` lists, except the prefixes `oly`, `fixture` and `ts`. Expected: all pass, `capi.foreign_client` included.
- [ ] **Step 6:** Run `./spur check nope`, `./spur check ecs nope` and `./spur check app negative_compile`. Expected: the first two fail, the third runs 5 tests.
- [ ] **Step 7:** Run `./spur games-test`, `./spur native-games-test` and `./spur tsan-test`, which now also run 6 at a time. Expected: pass. If one fails only in parallel, stop and report it.
- [ ] **Step 8:** Commit: `build: add ./spur check and run ctest in parallel`.

### Task 5: Docs and acceptance

**Files:** modify `docs/reference/contributor/commands.md`, `docs/reference/contributor/repository.md`, `docs/explanation/architecture/build-and-tests.md`, `docs/how-to/contributor/set-up-the-toolchain.md`, `.claude/skills/add-test-case/SKILL.md`, `CLAUDE.md`.

- [ ] **Step 1:** `commands.md`: tasks `check` and `clean`, preset `dev`, the two volumes, the parallel default, and `PRESET=native-games ./spur check render2d` for modules that need the native host.
- [ ] **Step 2:** `build-and-tests.md`: why two trees live in volumes, why the key exists, the label `slow`, and that `check` does not show what a header breaks in other modules. Update the diagram. `repository.md`: the new CMake helper.
- [ ] **Step 3:** `set-up-the-toolchain.md`: run `./spur images dev` once; delete `build/native-games` once; the old `build/debug-asan` on Windows can go; run `./spur clean` before deleting a worktree and after a compiler change; run `PRESET=dev ./spur configure` after editing the preset.
- [ ] **Step 4:** `add-test-case`: use `./spur check <module> <suite>`, and run the death executable through `./spur dev ./build/debug-asan/tests/...`. `CLAUDE.md`: one line for `check` and `clean`.
- [ ] **Step 5:** Measure on this machine, with ccache at its default and warm trees. Before each run, append a new `[[maybe_unused]]` constant with a different value, so ccache cannot answer; restore the files after.
  - `./spur check ecs queries` after `queries.cpp`: 10 s or less.
  - `./spur check ecs` after `world.cpp`: 20 s or less.
  - `./spur test` after `world.cpp`: 4 minutes or less, with the old test count plus 1.
- [ ] **Step 6:** In a second temporary worktree, run `./spur check core`. Expected: `docker volume ls` shows two keys, and `./spur check core` here rebuilds nothing. Run `./spur clean` there, then remove that worktree.
- [ ] **Step 7:** Commit: `docs: the local build loop`. CI passing is checked on the pull request, which you open or ask for.

## Execution

Recommended: **Native** (one session, one final review). The tasks are few, small and share the `Spurfile`. The alternative is **Subagent-driven**, with a review after each task.
