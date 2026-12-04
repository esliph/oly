# Oly — phase 3b: determinism across environments — design

Date: 2026-12-04. Written on `feature/engine-AAA` at `4ef9aa6`, after plan 3a closed. A short design that settles what
`2026-12-03-phase3-jobs-determinism-design.md` (called *the phase 3 spec* below) left open for plan 3b; it does not
replace it. Its gate is row 3 of the roadmap's acceptance matrix.

Marking as in the phase 3 spec: **[user decision]**, **[author decision]**, **[fact]**, **[inference]**,
**[hypothesis]**.

## 1. Intent

S5's `World` hash after 10 000 steps is equal on 1 thread and on 8 threads on `native`, and on `web` on one thread (phase
3 spec §2, row 3). This design decides where the `web` run of S5 is built.

## 2. Constraints found

- **[fact]** `oly_add_game` refuses to build a `native` game under Emscripten (`cmake/OlyGame.cmake:62-63`).
- **[fact]** The `enxame` target joins `native/*.cpp` and `desktop/*.cpp`, and depends on `native_host` (SDL) and
  `inspector_imgui` (`games/enxame/cmake/game.cmake:2-20`); it cannot build for `web` as it is.
- **[fact]** A `web` game is an ES6 module that exposes the C API (`-sMODULARIZE=1 -sEXPORT_ES6=1
  -sENVIRONMENT=node,web`, `cmake/OlyGame.cmake:162`); it has no `main`.
- **[fact]** Only `enxame.replay_determinism` checks S5, over 2 500 steps (`games/enxame/cmake/game.cmake`).
- **[inference]** No game preset passes `-mfma` (only `native-clang-avx2` does, `CMakePresets.json:91`), so turning
  contraction off should change no recorded hash. The plan checks it.

## 3. Approaches

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| a | Game only: under Emscripten, the Enxame's `game.cmake` declares a simulation-only `web` target and a game script builds it with `./spur wasm` and runs it in Node | no engine change; the disposable game keeps two targets | **chosen [user decision]** |
| b | Engine: `oly_add_game` or `oly` gains a headless mode that builds a `native` game for Node | reusable by any game and later by networking; changes public tooling (docs, `CHANGELOG.md`, `consumer-test`) for one consumer | rejected |

## 4. The design

1. **No floating-point contraction.** `-ffp-contract=off` joins the compile options every target of the engine, of the
   plugins and of the games receives (through `oly_add_game` and `oly_warnings`), on `native` and on `web` **[author
   decision]**: one place, so no target is left out and no hash moves without notice. `CHANGELOG.md` `## Unreleased`
   gains a line, since it changes how games build.
2. **S5 over 10 000 steps on `native`.** The hash is recorded on the current `HEAD` before any other change; then
   `enxame.hash.S5` (1 thread) and `enxame.hash.S5_threads8` check that value.
3. **S5 on `web`.** Under Emscripten, `games/enxame/cmake/game.cmake` declares a simulation-only target: `native/*.cpp`
   and `enxame_core`, without `desktop/`, `native_host` and `inspector_imgui`. It exports an `extern "C"` function that
   runs S5 and returns the hash. A game script builds it with `./spur wasm`, runs it in Node on one thread and compares
   the hash with item 2's value. The engine does not change **[user decision]**.
4. **If the hash diverges.** The runner can write the hash of every step, and the script names the first diverging step.
   The plan fixes the cause it shows; an engine-owned math function enters only if a libm call is that cause (phase 3
   spec §5.5).
5. **Docs.** The phase 3 section of `docs/reference/benchmarks/enxame/` records row 3. `limits.md` does not change:
   threads on `web` is already there since 3a.

## 5. Left to the builder

- The CMake spelling of the option, and whether it lives in `oly_warnings` or beside it.
- The name of the `web` target, of its exported function and of the script, and how `desktop/` and the native-only
  parts of `native/` are kept out.
- The S5 size of the 10 000-step test (the existing S5 tests use 2 000).
- How the script reads the `native` value: from `game.cmake`, or by running the native binary in the same call.
