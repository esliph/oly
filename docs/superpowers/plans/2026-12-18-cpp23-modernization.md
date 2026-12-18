# C++23 modernization

The repository builds as C++23. This plan moves the code to the C++23 idioms that every supported toolchain has: GCC 14 (native and MinGW) and Emscripten 3.1.74 (libc++). The public API may change; `docs/` and `## Unreleased` in `CHANGELOG.md` follow it.

Out of scope, because one of the toolchains lacks them: `std::flat_map`, `std::mdspan`, `std::stacktrace`, `std::move_only_function`. `std::unreachable` stays out too: `OLY_ASSERT(false, ...)` guards real error paths, some reached through the C API, and undefined behaviour in release is not an acceptable outcome there.

## Items

1. `OLY_ASSERT` takes a `std::format_string` instead of a `printf` format. The arguments are type-checked at compile time; `"%.*s", static_cast<int>(name.size()), name.data()` becomes `"{}", name`. The rendered text of every message stays the same, so the death tests keep matching. Formatting happens only on failure, through a non-template `std::vformat` in `assert.cpp`, so each call site only builds the `std::format_args`.
2. Deducing this (`this auto& self`) replaces the duplicated `const` and non-`const` overloads.
3. `std::expected<T, std::string>` replaces `bool` + `std::string& error` out-parameters and the `succeeded` + `error` pair of `LoadResult`.
4. `contains`, `starts_with`, `ends_with` replace `find(...) != npos`, `rfind(x, 0) == 0` and `compare(0, ...)`.
5. `std::print` / `std::println` replace `printf` / `fprintf` / `fputs`.
6. `std::format` replaces `std::ostringstream` that only builds text.
7. `std::to_underlying` replaces `static_cast` from an enum to its underlying integer.
8. `std::optional::and_then` / `transform` / `or_else` replace `if (optional)` chains, only where the code gets shorter.
9. `static operator()` on functors with no state.
10. `std::ranges::to`, `views::enumerate`, `views::zip` replace index loops outside the hot path (no change inside `each`/`eachBlock`, table or archetype loops). `enumerate` and `zip` first get a probe case in `engine/runtime/core/tests/cpp23.cpp` that must pass on `native`, `web` and `windows`.
11. `using` replaces `typedef` in C++ code; the C headers of the C API keep `typedef`.

## Execution

1. Phase 1, alone, on `ref/upgrade-cpp`: item 1 for the whole repository (the macro change breaks every caller at once) and the probes of item 10. Verify with `./spur test`, commit.
2. Phase 2, in parallel, one subagent per scope, each in its own worktree from the phase 1 commit: `ecs`, `app`, `assets`, `capi` + `environments` + `input` + `core`, `schema`, `plugins`, `games/enxame` + `templates`. Each applies items 2 to 11 in its scope, runs `./spur check <module>`, updates the `docs/` pages of its scope, and reports its public API changes. It does not touch `CHANGELOG.md`.
3. The `ecs` scope also runs the `spec-conformance-reviewer` and `perf-reviewer` agents.
4. Merge the scope branches into `ref/upgrade-cpp`, write the `CHANGELOG.md` entry, run `./spur test`, and run `./spur clean` in each worktree before removing it.
