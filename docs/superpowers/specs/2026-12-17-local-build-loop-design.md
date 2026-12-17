# Local build loop

Date: 2026-12-17. Status: waiting for approval. Size: a small change (build files and docs, no engine code).

Origin marks: **[user]** decided by the user, **[call]** proposed here and open to correction, **[measured]** from the
spike of section 3.

## 1. Intent

Editing a `.cpp`, a header or a test and running the tests of its module must answer in seconds on the user's machine
(Windows 11, Docker Desktop, 12 cores). Today `./spur test` reconfigures, builds every target and runs ctest one test at
a time, with the build tree on a Windows folder mounted in the container.

**Goals**

- `./spur check <module> [suite]` builds and tests only what it names.
- The full `./spur test` before a push drops from about 17 minutes to a few minutes after editing a `.cpp`.

**Non-goals**: merging the test executables, reducing who includes `world.hpp`, precompiled headers, unity builds, the
`wasm` and `windows` images.

**Anti-goals**: a weaker CI (`debug-asan` stays its build and the default of `./spur test`); two worktrees sharing one
build tree; a slow test that stops running anywhere.

## 2. Approaches

All three include Ninja, the `dev` preset, `check`, the `slow` label and parallel ctest. They differ in where the build
tree lives.

| Approach | Gain | Cost |
|---|---|---|
| A. Keep the Windows folder | simplest; `check ecs` about 20 s | the full ASan test stays at about 11 min |
| **B. Docker volumes for `dev` and `debug-asan`** | `check ecs` about 14 s, full ASan test about 2.5 min | Windows does not see those two trees; one volume per checkout to manage |
| C. Clone the repository inside WSL | no volume to manage | changes the terminal and the editor; not measured |

**Picked: B [user]**. It also speeds up the full test, and leaves the presets whose output the host reads (`release`,
the staged release) where they are.

## 3. Measurements

**[measured]** GCC 14, `-j6`, ccache off, one run per scenario, on a copy of commit `dab5a2f`. Sources stay on the Windows
folder in every column. Seconds.

| Scenario | Make, folder, ASan (today) | Ninja, folder, ASan | Ninja, volume, ASan | Ninja, volume, no ASan, lld | Ninja, folder, no ASan, lld |
|---|---|---|---|---|---|
| clean build | 1201 | 927 | 301 | 200 | 301 |
| reconfigure | 30 | 13 | 2.5 | 2.1 | 10 |
| `world.hpp`, `ecs` tests | 97 | 76 | 26 | 13 | 20 |
| `world.hpp`, everything | 1024 | 784 | 283 | 203 | 272 |
| `world.cpp`, `ecs` tests | 72 | 71 | 19 | 8 | 14 |
| `world.cpp`, everything | 749 | 545 | 65 | 26 | 41 |
| `queries.cpp`, `ecs` tests | 51 | 23 | 12 | 6 | 7 |
| ctest, one at a time | 265 | 205 | 175 | 104 | 81 |
| ctest, six at a time | 91 | 88 | 79 | 32 | 36 |

- Building only `ecs_queries` in the fourth configuration takes 4.4 to 5.0 s after editing `queries.cpp`, `world.cpp` or
  `world.hpp`.
- Starting a container takes about 2 s.
- The five `app.negative_compile.*` tests take 30 s together in that configuration: each runs a build, and they share a lock.
- lld and the missing ASan were measured together, so their separate gains are unknown here.

## 4. Design

### 4.1 Image

`Dockerfile` installs `ninja-build` and `lld`. Contributors run `./spur images dev` once.

### 4.2 Presets

- New `dev`: Debug, no sanitizer, tests on, benchmarks off, asserts on, generator Ninja,
  `CMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld`; with its build and test presets.
- `debug-asan` takes the generator Ninja and keeps the default linker **[call]**: it is the build of CI.
- `native-games` inherits Ninja from `debug-asan` **[call]**. CMake refuses an existing tree of another generator, so a
  contributor deletes `build/native-games` once; the docs say so.
- The other presets keep their generator.

### 4.3 Volumes

- `docker-compose.yaml` mounts two named volumes at `/app/build/dev` and `/app/build/debug-asan`, over the `./build` mount,
  in every service of the `dev` image (`build`, `run`, `dev`, `perf`). Paths inside the container do not change, so
  `./spur dev ./build/debug-asan/tests/<exe>` still works.
- The volume names carry a key of the checkout: `oly-build-<key>-dev` and `oly-build-<key>-debug-asan`. The Compose project
  name is fixed (`oly-engine`) and every checkout mounts at `/app`, so without the key two worktrees would mix their
  builds. `Spurfile` computes the key as a checksum of the checkout's host path and passes it as `OLY_CHECKOUT`; a direct
  `docker compose` call without it uses `default`.
- ccache stays in `build/.ccache`, which CI saves between runs.
- New host task `./spur clean` **[call]** removes the two volumes of this checkout. Run it before deleting a worktree,
  or its volumes stay (the `dev` tree measured 2 GB).

### 4.4 Targets per module

`oly_add_test` and `oly_add_contract_death` add their executable to `oly_tests_<module>`, through one helper that creates
the target on first use. `capi_foreign_client` is a plain `add_executable`, so `capi/tests/CMakeLists.txt` calls the
helper itself; without that, `check capi` would run a test nobody built.

### 4.5 `./spur check <module> [suite]`

- Preset `dev` unless `PRESET` is set. No module: exits 64 with the usage.
- Configures only when the tree has no `CMakeCache.txt`; the build re-runs CMake when a CMake file changes.
- With a module: builds `oly_tests_<module>`, runs `^<module>\.` without the label `slow`.
- With a suite: builds `<module>_<suite>`, runs `^<module>\.<suite>(\.|$)`, `slow` included, so
  `./spur check ecs fuzz_vs_model` works. `contract_death` is a suite.
- `--no-tests=error`, so a wrong name fails.

It does not show what a header of `ecs` breaks in other modules: the full `./spur test` does.

### 4.6 Slow tests

Label `slow`: `physics2d.determinism`, `ecs.fuzz_vs_model` and `app.negative_compile.*` **[call for the last]**. Only
`check <module>` skips them; `./spur test` and CI run all.

### 4.7 Parallel ctest

`test` and `check` default `CTEST_PARALLEL_LEVEL` to 6 in the `dev` and `wasm` images, the two CI already runs in
parallel; a host value still wins. The `windows` image stays at one test at a time **[call]**: Wine in parallel was not
measured.

### 4.8 Docs

`docs/reference/contributor/commands.md`, `docs/explanation/architecture/build-and-tests.md`,
`docs/how-to/contributor/set-up-the-toolchain.md`, the `add-test-case` skill and `CLAUDE.md` gain `check`, `dev`, the
volumes and `clean`. `CHANGELOG.md` follows `docs-style.md`.

## 5. Done when

On the user's machine, with ccache at its default:

1. `./spur check ecs queries` after editing `queries.cpp` answers in 10 s or less, and `./spur check ecs` after editing
   `world.cpp` in 20 s or less.
2. `./spur test` after editing `world.cpp` answers in 4 minutes or less, and runs the same number of tests as before.
3. `./spur check <module>` passes for every module and plugin with tests in the `dev` preset, `capi` included.
4. Two worktrees build without touching each other's volumes.
5. CI passes.

## 6. Left to the builder

The name of the CMake helper, the checksum command, the wording of the messages and the order of the commits.
