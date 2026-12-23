# `math` plugin and resources in the contexts: Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:subagent-driven-development or superpowers:executing-plans, task by task. Load `code-style`, `add-plugin` and `add-test-case` before the first line of code.

**Goal:** games get curves, a `Vector2`, a random generator and a hash from the engine, and handlers, tasks and hooks reach resources without `userData`.

**Architecture:** `plugins/math/` is a types-and-functions plugin like `shapes2d`: a `.oly` and inline headers, no install. `EngineContext` gains two forwards to the `World`.

**Tech Stack:** C++, CMake, doctest, `./spur` (Docker).

**Spec:** `docs/superpowers/specs/2026-12-23-math-and-context-resources-design.md`

## Global constraints

- Namespace `oly::math`; `DEPENDS core ecs app` and no `PLUGINS`; built on `native` and `web`.
- Same bits on both environments, except `approach`, `rotate`, `directionOf`, `angleOf`.
- `input::Vector2` does not change. No `insertResource` in the contexts, no global generator, no value noise, gaussian or `Vector3`.
- `pulsar` is named only in `docs/superpowers/`. Commits and docs in English; each task updates `docs/` and `CHANGELOG.md` (`## Unreleased`) with its own API.

## Decisions to review (the spec leaves them open)

- `length`, `normalize` and `normalizeOr` compute in `double` and return `float`. In `float`, the squares of a small vector underflow: `{1e-22, 0}` would normalize to a wrong length. Cost: one conversion and a `double` square root per call.
- `turnTowards` returns `angle + turn`, not wrapped to −π..π, so an interpolated angle never jumps.
- `mix` is `from + (to - from) * amount`; with `amount` 1 it may differ from `to` in the last bit. Documented.
- Only `vector * float`, not `float * vector`.
- `hashUnit(key)` adds the SplitMix64 constant before the finalizer, otherwise key 0 gives 0. `salt` is `uint64_t`.
- The port goes in a new folder, `/var/www/personal/experiments/pulsar/`, extracted from `pulsar_source.zip`. The zip stays as it is.
- Work and commits happen on the branch `feat/math-plugin`, from `develop`. No push.

## Review focus

1. A very small vector: `normalize` still gives length 1 (Task 2).
2. Turning across ±π, or from an angle of several turns: shortest way, no overshoot (Task 1).
3. Reused entity index or neighbouring salts: `hashUnit` gives different values (Task 3).
4. `below` with `count` 1 and `UINT32_MAX`: always under `count` (Task 3).
5. A resource reference kept across `spawn` in a handler: still valid (Task 4).

## Task 1: plugin and curves

**Files:** create `plugins/math/math.oly`, `plugins/math/native/CMakeLists.txt`, `native/include/oly/math/curves.hpp`, `native/tests/{CMakeLists.txt,curves.cpp,contract_death.cpp}`; modify `plugins/CMakeLists.txt` (unconditional block).

**Produces:**

```cpp
float mix(float from, float to, float amount);
Vector2 mix(const Vector2& from, const Vector2& to, float amount);
float saturate(float value);
float smoothstep(float low, float high, float value);
float approach(float rate, float deltaTime);
float wrapAngle(float angle);
float turnTowards(float angle, float target, float maxTurn);
```

- [ ] Create the branch `feat/math-plugin` from `develop`.
- [ ] Write `math.oly` (`struct Vector2 { x: f32, y: f32 }`, `struct Random { state: u64 }`) and the CMake wiring, copied from `shapes2d`.
- [ ] Write the failing suite `curves`. Exact bits through `std::bit_cast<uint32_t>`:
  - `mix(0.1f, 0.7f, 0.3f)` = `0x3e8f5c29`; `mix(0, 10, 1.5f)` = 15 (not clamped); the `Vector2` form equals the `float` form per field
  - `smoothstep(0.2f, 0.9f, 0.45f)` = `0x3e954568`; `smoothstep(0.9f, 0.2f, 0.45f)` = `0x3f355d4b`; 0 and 1 outside the range
  - `wrapAngle(10)` = `0xc0243f6c`; `wrapAngle(-100)` = `0x3f07ed80`
  - `turnTowards(3, -3, 0.1f)` = `0x40466666`; with `maxTurn` 1 it stops at the target, compared after `wrapAngle`; same from `3 + 4π`; `maxTurn` 0 returns `angle`
  - `saturate` of -1, 0.5, 2; `approach(0, 1)` = 0 and `approach(2, 0.5f)` ≈ 0.632121
- [ ] Write the death cases: `smoothstep_equal_edges` {"smoothstep:", "low"}, `turn_towards_negative_max_turn` {"turnTowards:", "maxTurn"}, `approach_negative_rate` {"approach:", "rate"}, `approach_negative_delta_time` {"approach:", "deltaTime"}.
- [ ] Run `./spur check math`: fails to compile.
- [ ] Implement `curves.hpp`. `wrapAngle` uses `std::remainder(angle, 2π)`, which is exact on every platform.
- [ ] Run `./spur check math`: passes. Commit `feat(math): add the plugin with its curves`.

## Task 2: `Vector2`

**Files:** create `include/oly/math/vector.hpp`, `tests/vector.cpp`; modify `tests/CMakeLists.txt`, `tests/contract_death.cpp`.

**Produces:** `vectorOf(const T&)`, `operator+`, `operator-`, `operator*(Vector2, float)`, `dot`, `length`, `perpendicular`, `normalize`, `normalizeOr(vector, fallback)`, `rotate(vector, angle)`, `directionOf(angle)`, `angleOf(vector)`.

- [ ] Write the failing suite `vector`. With `v = {0.3f, -0.7f}`:
  - `dot(v, {1.1f, 0.9f})` = `0xbe999999`; `length(v)` = `0x3f42f6bb`; `normalize(v)` = `{0x3ec9afcb, 0xbf6b4d17}`
  - `normalize({1e-22f, 0})` = `{1, 0}`; `length({3e30f, 4e30f})` ≈ 5e30, not infinite
  - `normalizeOr({0, 0}, {0, 1})` = `{0, 1}`; `perpendicular({1, 2})` = `{-2, 1}`
  - `rotate({1, 0}, π/2)` ≈ `{0, 1}`; `angleOf(directionOf(0.7f))` ≈ 0.7
  - `static_assert` through a `requires` in a template: `vectorOf` accepts a local `{float x, y}` type and refuses one with `z` and one with `int` members
- [ ] Write the death case `normalize_zero` {"normalize:", "length 0"}. Run `./spur check math`: fails to compile.
- [ ] Implement. `vectorOf` is constrained by a concept: `x` and `y` are `float`, and there is no `z`.
- [ ] Run `./spur check math`: passes. Commit `feat(math): add Vector2 operations`.

## Task 3: `Random`, hash, and the two environments

**Files:** create `include/oly/math/{random.hpp,hash.hpp}`, `tests/{random.cpp,hash.cpp,restore.cpp}`; modify `tests/CMakeLists.txt`, `tests/contract_death.cpp`.

**Produces:**

```cpp
uint64_t nextBits(Random& random);
float unit(Random& random);
float between(Random& random, float low, float high);
uint32_t below(Random& random, uint32_t count);
float hashUnit(uint64_t key);
float hashUnit(ecs::Entity entity, uint64_t salt);
```

- [ ] Write the failing suite `random`:
  - `Random{1234567}`: `nextBits` gives `0x599ed017fb08fc85`, `0x2c73f08458540fa5`, `0x883ebce5a3f27c77`; `Random{0}` starts with `0xe220a8397b1dcdaf`
  - `Random{42}`: first `unit` = `0x3f3dd732`; first `between(-3, 5)` = `0x403bae64`; `below(10)` gives 7, 1, 2, 3
  - 10 000 draws: `unit` in [0, 1), `below(1)` always 0, `below(UINT32_MAX)` always under `count`
- [ ] Write the failing suite `hash`: `hashUnit(0)` = `0x3f6220a8`, `hashUnit(1)` = `0x3f110a2d`; entity `{7, 3}` with salt 0 = `0x3f68475a`, with salt 1 = `0x3f515da1`; `{7, 4}` salt 0 = `0x3f21bd5f`; `{8, 3}` salt 0 = `0x3eeae816`.
- [ ] Write the failing suite `restore`: a test resource with a `math::Random` field, saved after 3 draws and restored in a new `World`, gives the same next 5 values. The reflection table is written by hand, as in `plugins/physics2d/native/tests/support/reflection_table.hpp`.
- [ ] Write the death case `below_zero_count` {"below:", "count"}. Run `./spur check math`: fails to compile.
- [ ] Implement, sharing one finalizer:
  - `unit` = `(bits >> 40) * 2^-24`; `below` = `((bits >> 32) * count) >> 32`
  - `hashUnit(entity, salt)`: with `scramble(k)` = finalizer of `k + 0x9e3779b97f4a7c15`, hash `scramble(scramble(index << 32 | generation) + salt)`
- [ ] Run `./spur check math`, `PRESET=release ./spur check math` and `PRESET=wasm-debug ./spur check math`: all pass with the same bits.
- [ ] Write `docs/reference/plugins/math.md` (functions, contracts, the bit guarantee and its two limits: the four functions, and libraries without `-ffp-contract=off`), then every row `add-plugin` step 6 lists, plus the glossary and `errors.md`.
- [ ] Rewrite the C++ part of `docs/how-to/gameplay/random-spawn-positions.md`: a `.oly` resource with a `math::Random` field, `below(random, 4)` and `unit(random)`; remove the note that a save loses the generator.
- [ ] Run `check_wiring.py math`, `check_boundaries.py`, `check_links.py` and `./spur format-check`: no problems. Commit `feat(math): add Random and the hash`.

## Task 4: resources in the contexts

**Files:** modify `engine/runtime/app/include/oly/app/context.hpp`, `engine/runtime/app/tests/{CMakeLists.txt,contract_death.cpp}`, `docs/reference/cpp/engine-and-systems.md`, `CHANGELOG.md`; create `engine/runtime/app/tests/context_resources.cpp`.

**Produces:** in `EngineContext`, `template <class T> T& resource()` and `template <class T> T* tryResource() noexcept`.

- [ ] Write the failing suite `context_resources`: a handler, a task and a state hook each read a resource, change it, and the `World` shows the change; `tryResource` gives `nullptr` with none and the `World`'s address with one; a reference taken before 1 000 `spawn` calls in a handler still writes to the resource.
- [ ] Write the death case `context_missing_resource` {"resource type=", "not inserted"}, called from a handler, in the function, the table and `CASES`.
- [ ] Run `./spur check app context_resources`: fails to compile. Implement as forwards to `world_`.
- [ ] Run `./spur check app`: passes. Update the docs and the changelog. Commit `feat(app): reach resources from the contexts`.
- [ ] Run the full `./spur test` and `PRESET=wasm-debug ./spur test`: pass.

## Task 5: port `pulsar` (outside this repository)

- [ ] Extract the zip to `/var/www/personal/experiments/pulsar/`, configure with `FETCHCONTENT_SOURCE_DIR_OLY` on this checkout and `OLY_BUILD_NATIVE_HOST=ON`, in the `dev` container. Record that build and tests pass before any change.
- [ ] `pulsar.oly`: `random: math::Random`. `game.cmake`: `PLUGINS sdl_renderer math`; link `oly::math` to `pulsar_spatial_grid_test`. `main.cpp`: `.random = {RoundSeed}`.
- [ ] Delete `native/random.hpp`; move `enemies.cpp`, `combat.cpp` and the grid test to `unit` and `between`.
- [ ] `shatter` draws from `context.resource<game::Round>().random`; `seedOf` and the salt go away.
- [ ] `player.cpp:124` and `enemies.cpp:106` use `approach`. `motion.cpp:8` stays: it computes what remains, not the fraction.
- [ ] Build, run `ctest` (grid test and 600 headless frames): pass. The user plays it once in a window, which closes the stage.
