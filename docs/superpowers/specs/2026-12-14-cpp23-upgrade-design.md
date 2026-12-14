# Oly — upgrade to C++23 — design

Date: 2026-12-14. Written on `ref/upgrade-cpp` at `5966c54`.

Marking: **[user decision]**, **[author decision]**, **[fact]**, **[inference]**, **[hypothesis]**.

## 1. Intent

Oly compiles as C++20 today. Moving it to C++23 lets new code use the newer language and library features, and the
change also modernizes a set of existing spots where a C++23 feature removes duplicated or hand-written code
**[user decision]**.

## 2. Goals, non-goals, anti-goals

Goals:

- Every target compiles as C++23 on the four toolchains: GCC 14 (`native`), MinGW GCC 14 (`windows`), the
  clang/libc++ of Emscripten 3.1.74 (`web`), and the emsdk clang used as a native compiler in the `wasm` image
  (presets `schema-tool` and `native-clang*`).
- A probe test proves that each feature the project allows compiles on the four toolchains.
- `docs/reference/contributor/code-style.md` lists the allowed features and the rules for using them.
- Three groups of existing code move to C++23 **[user decision]** (§5).

Non-goals:

- `std::expected` in public API: `World::checkInvariants` and its family (`std::string* why`),
  `essentials2d`/`essentials3d` `checkHierarchy`, `LoadReport`, `inspector::WriteError`, `AssetSource::read` and
  `AssetLoader`'s `fail()`. They change together, later, in their own change **[user decision]**.
- `std::print`/`std::println` **[author decision]**: 10 call sites, the main one in `assert.cpp`, which stays minimal;
  `<format>` probably grows the WASM binary **[hypothesis]**.
- `views::zip`/`views::enumerate`, `[[assume]]` and multidimensional `operator[]`: not chosen.
- Newer compilers (GCC 15, a newer Emscripten) for `std::mdspan`, `std::flat_map`, `std::generator` **[user decision]**.
  The newer libstdc++ of the `wasm` image (§5, commit 1) is not one: the compiler stays the emsdk LLVM.
- The C API: `c_api.h` and `engine_api.h` stay valid C11.

Anti-goals:

- A behavior change. Every group is a refactoring: the same messages, the same results, the same tests pass.
- A cost regression on the ECS hot path (`table`, `entity_store`, `world`, `snapshot`).
- A feature that one toolchain lacks entering the code because the other two accept it.

## 3. Constraints

- The standard is set in `cmake/OlyOptions.cmake:1-2`, `cmake/OlyModule.cmake:17,29`, `cmake/OlyPlugin.cmake:133`,
  `CMakePresets.json:8` and `.clang-format:6` **[fact]**.
- `OlyModule.cmake` publishes `cxx_std_20` as `PUBLIC`/`INTERFACE`, so a game and a plugin outside the repository
  inherit the standard **[fact]**. Moving to `cxx_std_23` makes them compile as C++23: a public change, recorded in
  `CHANGELOG.md` under `### Breaking` **[inference]**.
- `CMAKE_MINIMUM` is 3.25; `cxx_std_23` needs 3.20 **[fact]**.
- The `wasm` image (`Dockerfile.wasm`, base `emscripten/emsdk`, Ubuntu) uses the emsdk clang as the native compiler
  (`CC=clang CXX=clang++`) for `oly-schema` (preset `schema-tool`, which every `wasm-games*` configure needs) and for
  the cost-ladder presets `native-clang`, `native-clang-32`, `native-clang-32-scalar`, `native-clang-avx2`, which
  build tests **[fact]**. That clang compiles against Ubuntu's libstdc++ 11, and `g++-multilib` gives the i386 one
  for `-m32` **[fact]**. libstdc++ 11 has no `std::expected`, `std::unreachable` or `std::ranges::to` **[fact]**.
  The ladder uses the emsdk LLVM so native and WASM compare the same compiler **[fact]**: that compiler stays.
- The rules of `CLAUDE.md` hold: toolchain only through `./spur`; when `table`, `entity_store` or `world` change, the
  `spec-conformance-reviewer` and `perf-reviewer` agents run; a new test uses the `add-test-case` skill; formatting
  only through `./spur format`.

## 4. Approaches

- **A. One branch, one commit per group** **[user decision]**. The standard switch with the probe first, then each
  modernization group. Every commit builds and passes the tests on the four toolchains. One review cycle; each
  step reverts on its own.
- B. One pull request per group, in sequence. Smaller reviews, but four build, CI and merge cycles for one goal.
  Rejected: the probe already isolates the main risk, a toolchain without a feature.

## 5. Design

### Commit 1: switch to C++23

- `cxx_std_23` / `CMAKE_CXX_STANDARD 23` in the five places of §3.
- The `wasm` image gets a libstdc++ 14 for its native clang, x86-64 and i386 (for `native-clang-32*`), keeping the
  emsdk LLVM as the compiler **[user decision]**. The version lives in `toolchain.env`, as every toolchain version
  does. How to install it on the image's Ubuntu (a toolchain PPA, a newer base, or another way) is the builder's
  first step, checked before any other commit. If no way gives libstdc++ 14 for both architectures, the work stops
  there and goes back to the user: the answer changes which features are allowed.
- `.clang-format`: `Standard: c++23` if clang-format 22 accepts it, else `Latest`. `./spur format-check` on the
  whole tree gives no diff; if the new value reformats existing code, keep `c++20` and record why in the file
  **[author decision]**.
- The probe: a doctest suite in `engine/runtime/core/tests/` (through `add-test-case`) that uses each allowed feature
  in a small real case: deducing `this`, `std::expected` (value, error, `and_then`/`transform_error`),
  `std::unreachable`, `std::to_underlying`, `std::ranges::to`, `std::string_view::contains`. It runs in every test run
  of the four toolchains (`native`, `web`, `windows` and the `native-clang*` presets), so the list in `code-style.md` cannot drift from what compiles **[author decision]**.
- `docs/reference/contributor/code-style.md` gains a section "C++23" with:
  - the allowed features (the probe's list);
  - the features left out, with the toolchain that lacks them: `std::generator` (libc++ of Emscripten 3.1.74),
    `std::mdspan` and `std::flat_map` (libstdc++ 14), `std::move_only_function`, `std::stacktrace`; and
    `std::print` by decision (§2). Each is checked against the real toolchains while writing the probe; the doc lists
    what was verified, not this paragraph;
  - the rules of §5's groups: deducing `this` for const/non-const pairs with the same body; `std::expected<T,
    std::string>` for an internal operation that fails with a message; `std::unreachable` only after a `switch` that
    covers every value of an enum whose value never comes from outside data.
- Text that names C++20: `README.md`, `CLAUDE.md`, `docs/explanation/architecture/README.md`, `docs/reference/c-api.md` and
  `docs/explanation/architecture/capi.md` (the C headers "compile as C11 and as C++23"), `.claude/agents/perf-reviewer.md`,
  `.claude/agents/spec-conformance-reviewer.md`. The plans in `docs/superpowers/plans/` and the older specs stay: they are history.
- `CHANGELOG.md`, `## Unreleased`, `### Breaking`: Oly compiles as C++23 and its modules export `cxx_std_23`, so a
  game and a plugin compile as C++23 with GCC 14 or newer.

### Commit 2: mechanical changes

- **Deducing `this`** on the 12 pairs whose bodies are the same **[fact]**:
  `engine.hpp` `assets()`, `actions()`, `schedule()`; `store.hpp` `get`; `small_map.hpp` `find`, `begin`, `end`,
  `lowerBound`; `entity_store.hpp` `record`; `table.hpp` `Column::at`, `Table::column`. `World::tryGetById` stays as
  two overloads: only the non-const one calls `markRow` **[fact]**. Call sites do not change, so there is no
  `CHANGELOG.md` line **[author decision]**.
- **`std::to_underlying`** on the ~15 `static_cast` of an `enum class` to its integer in non-test code and the ~12 in
  tests (`c_api.cpp`, `physical_button.hpp`, `save.cpp`, `save_reader.cpp`, `parser.cpp`, `action_map.cpp`,
  `physical_button` tests). Where the cast picked a type other than the underlying one (for a comparison or a loop
  bound), keep the type the expression needs; `-Werror` catches a sign or width mismatch.
- **`std::unreachable`** in place of the dummy `return` after a `switch` that covers every enumerator
  (`frontend.cpp`, `text.cpp`, `schedule_graph.cpp`, `schema.cpp`, `layout.cpp`, `cpp_emitter.cpp`, and others the
  builder finds). A site whose enum value can come from bytes (a save, the C API, parsed text before it is checked)
  keeps its fallback; `restore.cpp:73` and `conversion.cpp:29` are suspects **[inference]**. The 9
  `OLY_ASSERT(false, ...)` and the `default:` catch-alls stay: they check a contract.

### Commit 3: `std::expected` in internal code

Error type `std::string`, with the messages unchanged, since tests compare them **[author decision]**.

- `TypeConversion::plan` (`engine/runtime/app/src/conversion.hpp`): null pointer plus `refusal` becomes
  `std::expected<std::unique_ptr<TypeConversion>, std::string>`.
- `TypeConversion::convert` and `convertValue`: `bool` plus `error` becomes `std::expected<void, std::string>`.
- `LoadResult` (`engine/runtime/assets/src/loader_threads.hpp`): `succeeded` plus `error`. The builder decides the
  shape; the fields the main thread needs on failure (`sequence`, `handle`, `reload`, `stamp`, as the code shows)
  stay outside the `expected`.
- The codegen: `applyUses` (`generator.cpp:146`) returns the missing plugin as an `optional<string>`, and
  `generator.cpp:48,120` and `layout.cpp:74` return `nullopt` with the error written elsewhere. Each moves to
  `std::expected` when the error is a value the caller passes on; a function that writes to the diagnostics
  `std::ostream` as its contract keeps it.
- Out of this commit: objects that keep an error as state (`save_format.hpp` `refusal_` plus `ok()`) and everything
  public listed in §2.

### Commit 4: ranges

- **`std::ranges::to`** on loops whose body is one `push_back`/`emplace_back`/`insert` of a projection, with or
  without a `reserve` before (~47 sites, `inspector/plugin.cpp`, `server.cpp`, `snapshot.cpp`, `world.cpp`,
  `action_map.cpp`, `merge.cpp`, ...). `ranges::to` reserves when the range is sized and the container can reserve
  **[fact]**, so a `reserve` loop over a sized range keeps its single allocation. A loop over a range that is not
  sized (`views::filter`) with a `reserve` stays as a loop. The benchmark code stays: it measures the loop shape
  **[author decision]**.
- **`contains`** on the ~99 `find(...) != npos` of the tests. The non-test sites keep `find`: they use the position.
- `perf-reviewer` checks the converted ECS loops (`snapshot.cpp`, `world.cpp`) in the generated code; a site that
  comes out worse goes back to the loop.

### Verification, every commit

- `./spur format-check`, and the native, web and windows builds and test runs, `./spur schema-tool`, and the four
  `native-clang*` builds and test runs (`./spur --list` names the tasks).
- `games/enxame` builds in local mode after commit 1: it is the consumer that inherits `cxx_std_23`.
- Commits 2 and 4 touch `table.hpp`, `entity_store.hpp` and `world.cpp`: `spec-conformance-reviewer` and
  `perf-reviewer` run on them; `checkInvariants` needs no change, since no structural logic changes **[inference]**.

## 6. Left to the builder

- How to install libstdc++ 14 on the `wasm` image, under the stop rule of commit 1.
- The exact list of sites in each group, from the survey counts above: they come from grep and are approximate.
- The shape of `LoadResult`.
- Which `switch` sites can take `std::unreachable`, under the rule of commit 2.
- The probe's file name and cases.
