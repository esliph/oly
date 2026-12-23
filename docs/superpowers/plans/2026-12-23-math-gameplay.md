# `math` for gameplay: Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:subagent-driven-development or superpowers:executing-plans, task by task. Load `code-style` and `add-test-case` before the first line of code.

**Goal:** `math` gains movement, ranges, chance, easing, a spring and aiming, each used by a gameplay recipe.

**Architecture:** inline free functions on plain values in `plugins/math/native/include/oly/math/`, with three new headers (`easing.hpp`, `spring.hpp`, `aiming.hpp`). No system, no install, no change to `math.oly`.

**Tech Stack:** C++23, CMake, doctest, `./spur` (Docker).

**Spec:** `docs/superpowers/specs/2026-12-23-math-gameplay-design.md`

## Global constraints

- Work on the branch `feat/math-plugin`. No push. `games/enxame` does not change. No `limitLength`.
- Same bits on `native` and `web` for everything but `springStep` and `advanceSpring`. Bits are compared with the `bitsOf` each suite declares.
- Commits and docs in English. Each task updates `docs/reference/plugins/math.md`, the `math` table of `docs/reference/errors.md` and `## Unreleased` of `CHANGELOG.md` with its own API.
- A new header also enters the "C++ namespace and headers" row of `math.md`; a new suite enters `plugins/math/native/tests/CMakeLists.txt`; a death case enters the function, the table of `contract_death.cpp` and `CASES`.
- A recipe that uses `math` says `PLUGINS math` in its intro. Its TypeScript section does not change. A new recipe follows "How-to" in `docs/reference/contributor/docs-style.md` and gets a row in `docs/README.md`.
- **"Check math"** below means all three: `./spur check math`, `PRESET=release ./spur check math`, `PRESET=wasm-debug ./spur check math`.
- **"Check docs"** means `git add -N` on new pages, then `./spur dev python3 -I tools/check_links.py --root .` and `./spur format-check`.

## Review focus

1. `wrap` of a value just under `low`: `low`, never `high` (Task 1).
2. A mover already at its target, or one whose distance squared overflows a `float`: no `NaN` (Task 1).
3. A timer past its end: easing stays at 1 (Task 2).
4. A target as fast as the projectile, or a shooter on top of the target: a correct answer, no division by zero (Task 3).
5. A very long `deltaTime`, or `damping` of exactly 1: the spring settles at the target (Task 4).

## Task 1: movement, ranges and draws

**Files:** modify `curves.hpp`, `vector.hpp`, `random.hpp`, their suites `curves.cpp`, `vector.cpp`, `random.cpp`, and `contract_death.cpp`; the recipes `pair-two-queries.md`, `homing-projectile.md`, `temporary-status-effect.md`, `find-the-nearest-entity.md`, `keep-inside-the-screen.md`, `ramp-up-difficulty.md`; create `drop-loot-by-chance.md`, `move-to-a-point.md`.

**Produces:**

```cpp
// curves.hpp
float moveTowards(float from, float target, float maxDistance);
float wrap(float value, float low, float high);
float fraction(float low, float high, float value);
float remap(float value, float fromLow, float fromHigh, float toLow, float toHigh);
// vector.hpp
float distanceSquared(const Vector2& from, const Vector2& to);
float distance(const Vector2& from, const Vector2& to);
Vector2 moveTowards(const Vector2& from, const Vector2& target, float maxDistance);
// random.hpp
bool chance(Random& random, float probability);
Vector2 between(Random& random, const Vector2& low, const Vector2& high);
```

- [ ] Write the failing tests in `curves`:
  - `moveTowards(0.1f, 0.7f, 0.2f)` = `0x3e99999a`; `(0.7f, 0.1f, 0.2f)` = 0.5; with `maxDistance` 1 returns exactly 0.7f; with 0 returns `from`
  - `wrap(-10.3f, 0, 640)` = `0x441d6ccd`; `wrap(7.9f, -1.5f, 2.5f)` = `0xbdcccd00`; `wrap(640, 0, 640)` = 0; `wrap(-1e-6f, 0, 640)` = 0
  - `fraction(0.2f, 0.9f, 0.45f)` = `0x3eb6db6d`; `fraction(0, 10, 15)` = 1.5; `remap(0.45f, 0.2f, 0.9f, 80, 200)` = `0x42f5b6db`
- [ ] Write the failing tests in `vector`, with `a = {0.3f, -0.7f}` and `b = {4.1f, -2.3f}`:
  - `distanceSquared(a, b)` = `0x41880000`; `distance(a, b)` = `0x4083f07b`
  - `moveTowards(a, b, 1.5f)` = `{0x3fd75aa0, 0xbfa41b60}`; with `maxDistance` 100 returns exactly `b`; `moveTowards(a, a, 0)` returns `a`
  - `moveTowards({0, 0}, {3e30f, 4e30f}, 5)` = `{3, 4}`
- [ ] Write the failing tests in `random`, with `Random{42}`: `between({0, 0}, {640, 360})` = `{0x43ed4cfe, 0x4266455d}`; over 10 000 draws `chance(random, 0)` is never true and `chance(random, 1)` always is; `chance` advances the state like one `unit`.
- [ ] Write the death cases: `move_towards_negative_max_distance` {"moveTowards:", "maxDistance"}, `move_towards_vector_negative_max_distance` (the same), `wrap_empty_range` {"wrap:", "low"}, `fraction_equal_edges` {"fraction:", "low"}, `remap_equal_edges` {"remap:", "fromLow"}.
- [ ] Run `./spur check math`: fails to compile.
- [ ] Implement:
  - `moveTowards` for `Vector2` uses `detail::preciseLength` of `target - from` and scales by `static_cast<float>(maxDistance / remaining)`
  - `remap` has its own assert, so the message names the function the game called
  - `between` draws `x` and `y` in two statements, with the comment `// Two statements: the order of the draws inside one call is up to the compiler.`
  - `wrap` is not the `floor` form, which returns `high` for a value just under `low`:

```cpp
const float span = high - low;
float offset = std::fmod(value - low, span);

if (offset < 0.0f) {
  offset += span;
}

const float wrapped = low + offset;

// The sums above may round up to high, which is outside the range.
return wrapped < high ? wrapped : low;
```

- [ ] Check math: passes with the same bits in the three presets.
- [ ] Update `math.md`: the new rows, and the three corrections of spec §5 (one draw per statement or inside braces; `normalizeOr` where two points may coincide; `Vector2{body.velocityX, body.velocityY}`). In `remap`, say that swapped arguments compile and show the clamped form `mix(80, 200, saturate(fraction(0, 10, wave)))`.
- [ ] Update the recipes:
  - chase in `pair-two-queries`, `homing-projectile`, `temporary-status-effect`: `normalizeOr(vectorOf(target) - vectorOf(position), {0.0f, 0.0f})` times the speed; `touches` in `pair-two-queries` uses `distanceSquared`
  - `find-the-nearest-entity`: `distanceSquared`, and the local is named `nearestSquared`
  - `keep-inside-the-screen`: `wrap(position.x, 0.0f, WorldWidth)`, and the sentence on the second `fmod` stays only for TypeScript
  - `ramp-up-difficulty`: the speed goes from `BaseSpeed` 80 to `TopSpeed` 200 over `RampWaves` 10, with `mix`, `saturate` and `fraction`
- [ ] Write the new recipes:
  - `drop-loot-by-chance.md`: a dying enemy drops a coin with `chance(random, 0.25f)`, at its position plus `between(random, {-12, -12}, {12, 12})`; the `math::Random` is a field of a `.oly` resource
  - `move-to-a-point.md`: an entity goes to a `Destination { point: math::Vector2 }` with `moveTowards`; under `SlowRadius` its speed is `remap(distance, 0, SlowRadius, MinSpeed, MaxSpeed)`; it removes `Destination` on arrival, which is an exact comparison because `moveTowards` returns the target
- [ ] Check docs. Commit `feat(math): add movement, ranges and chance`.

## Task 2: easing

**Files:** create `easing.hpp`, `tests/easing.cpp`, `docs/how-to/gameplay/animate-with-easing.md`.

**Consumes:** `saturate` of `curves.hpp`.

**Produces:** `float easeInQuadratic(float amount)`, and the same signature for `easeOutQuadratic`, `easeInCubic`, `easeOutCubic`, `easeOutBack`, `easeOutBounce`.

- [ ] Write the failing suite `easing`:
  - every function: exactly 0 at 0 and at -1, exactly 1 at 1 and at 1.5
  - at 0.3f, in the order of **Produces**: `0x3db851ec`, `0x3f028f5c`, `0x3cdd2f1c`, `0x3f283127`, `0x3f6839d2`, `0x3f2e3d72`
  - `easeOutBounce` in its other arcs: 0.5f = `0x3f440000`, 0.8f = `0x3f70a3d7`, 0.95f = `0x3f7c0a3d`
  - the maximum of `easeOutBack` over 1 000 even samples is ≈ 1.1
- [ ] Run `./spur check math easing`: fails to compile.
- [ ] Implement. The "out" of the quadratic and the cubic is `1 - easeIn(1 - amount)`. The other two:

```cpp
inline float easeOutBack(float amount) {
  // Penner's constant: the curve passes the end by 10%.
  constexpr float Overshoot = 1.70158f;

  const float remaining = 1.0f - saturate(amount);

  return 1.0f - remaining * remaining * ((Overshoot + 1.0f) * remaining - Overshoot);
}
```

  `easeOutBounce`: with `position = saturate(amount) * 2.75f`, each arc is `(position - center)² + height`:

| `position` under | `center` | `height` |
|---|---|---|
| 1 | 0 | 0 |
| 2 | 1.5 | 0.75 |
| 2.5 | 2.25 | 0.9375 |
| otherwise | 2.625 | 0.984375 |

- [ ] Check math: passes with the same bits.
- [ ] Write the recipe: an entity appears by growing from 0 to its full `Scale` in 0.4 s, with a component `Appearing { elapsed: f32 }` and `easeOutBack(elapsed / AppearSeconds)`, removed at the end; then a table that says when to pick each curve, with `smoothstep(0, 1, amount)` for "in-out". Update `math.md` and `CHANGELOG.md`.
- [ ] Check docs. Commit `feat(math): add easing curves`.

## Task 3: aiming

**Files:** create `aiming.hpp`, `tests/aiming.cpp`, `docs/how-to/gameplay/lead-a-moving-target.md`; modify `contract_death.cpp`.

**Produces:** `std::optional<float> interceptTime(const Vector2& offset, const Vector2& targetVelocity, float projectileSpeed)`; `offset` is the target minus the shooter.

- [ ] Write the failing suite `aiming`:

| `offset` | `targetVelocity` | speed | result |
|---|---|---|---|
| {300, 0} | {0, 200} | 600 | `0x3f07c3b6` |
| {30.3f, -70.7f} | {-11.1f, 42.9f} | 90.5f | `0x3f12e3a4` |
| {300, 400} | {0, 0} | 100 | 5 |
| {300, 0} | {-900, 0} | 500 | `0x3e5b6db7`, the first of two hits |
| {300, 0} | {-3, 4} | 5 | 50, equal speeds and closing |
| {300, 0} | {3, 4} | 5 | `nullopt`, equal speeds and moving away |
| {300, 0} | {0, 5} | 5 | `nullopt`, equal speeds and perpendicular |
| {300, 0} | {600, 0} | 500 | `nullopt`, faster and moving away |
| {0, 0} | {1, 1} | 5 | 0 |

  and a sweep of 1 000 random cases, drawn with `between`, where each hit satisfies `length(offset + targetVelocity * time) ≈ projectileSpeed * time` to a relative 1e-4, for times under 100 s.
- [ ] Write the death case `intercept_time_zero_speed` {"interceptTime:", "projectileSpeed"}. Run `./spur check math aiming`: fails to compile.
- [ ] Implement, with every input widened to `double` before the products:

```cpp
// |offset + targetVelocity * t| = projectileSpeed * t, squared: quadratic * t^2 + 2 * halfLinear * t + constant = 0.
const double quadratic = velocityX * velocityX + velocityY * velocityY - speed * speed;
const double halfLinear = offsetX * velocityX + offsetY * velocityY;
const double constant = offsetX * offsetX + offsetY * offsetY;
const double discriminant = halfLinear * halfLinear - quadratic * constant;

if (constant == 0.0) {
  return 0.0f;
}

if (discriminant < 0.0) {
  return std::nullopt;
}

const double root = std::sqrt(discriminant);

// Each branch adds two terms of the same sign, so nothing cancels, and quadratic == 0 needs no case.
if (halfLinear > 0.0) {
  return quadratic < 0.0 ? std::optional<float>(static_cast<float>((halfLinear + root) / -quadratic)) : std::nullopt;
}

const double divisor = root - halfLinear;

return divisor > 0.0 ? std::optional<float>(static_cast<float>(constant / divisor)) : std::nullopt;
```

- [ ] Check math: passes with the same bits.
- [ ] Write the recipe: a turret fires at a target with a `Body`, returns when there is no time or it is longer than `BulletSeconds`, and aims at `normalizeOr(offset + targetVelocity * *time, {1.0f, 0.0f})`. Update `math.md` and `CHANGELOG.md`.
- [ ] Check docs. Commit `feat(math): add interceptTime`.

## Task 4: spring

**Files:** create `spring.hpp`, `tests/spring.cpp`; modify `contract_death.cpp`, `docs/how-to/gameplay/camera-that-follows.md`, `docs/explanation/architecture/plugins.md` (its `math` section says which operations give the same bits).

**Produces:**

```cpp
struct SpringStep { float valueFromValue; float valueFromVelocity; float velocityFromValue; float velocityFromVelocity; };
SpringStep springStep(float frequency, float damping, float deltaTime);
void advanceSpring(const SpringStep& step, float& value, float& velocity, float target);
void advanceSpring(const SpringStep& step, Vector2& value, Vector2& velocity, const Vector2& target);
```

- [ ] Write the failing suite `spring`, with `doctest::Approx` and an epsilon of 1e-3, since the bits are not guaranteed:
  - `frequency` 1, `damping` 0, `deltaTime` 0.5 from value 0 to target 1: value 2, velocity 0 (half a period)
  - 60 steps of 1/60 s end where one step of 1 s does, for `damping` 0.2, 0.5, 0.999 and 1
  - `damping` 0.3 passes the target; `damping` 1 from rest never does
  - `springStep(2, 0.5f, 1000)` and `springStep(2, 1, 1000)`: value at the target, velocity 0, both finite
  - `deltaTime` 0 changes nothing; at rest on the target nothing changes; the `Vector2` form equals the `float` form per field
- [ ] Write the death cases `spring_step_zero_frequency` {"springStep:", "frequency"}, `spring_step_negative_delta_time` {"springStep:", "deltaTime"}, `spring_step_damping_out_of_range` {"springStep:", "damping"}. Run `./spur check math spring`: fails to compile.
- [ ] Implement, with one assert per argument and a comment above `springStep` that its bits differ between `native` and `web`:

```cpp
const float angular = 2.0f * std::numbers::pi_v<float> * frequency;
const float decay = damping * angular;
const float oscillation = angular * std::sqrt(1.0f - damping * damping);

const float envelope = std::exp(-decay * deltaTime);
const float cosine = std::cos(oscillation * deltaTime);
// sin(w * t) / w tends to t as w tends to 0, which is the critical damping.
const float sine = oscillation > 0.0f ? std::sin(oscillation * deltaTime) / oscillation : deltaTime;

return SpringStep{
  envelope * (cosine + decay * sine),
  envelope * sine,
  -envelope * angular * angular * sine,
  envelope * (cosine - decay * sine),
};
```

  `advanceSpring`: with `offset = value - target` and the previous velocity, `value = target + valueFromValue * offset + valueFromVelocity * velocity` and `velocity = velocityFromValue * offset + velocityFromVelocity * velocity`.
- [ ] Check math: passes.
- [ ] Add `## Follow with a spring` to `camera-that-follows.md`: a `.oly` resource `CameraFollow { velocity: math::Vector2 }`, `springStep` computed once per step, and `Camera` written back field by field. Update `math.md` (spring out of the guarantee; `approach` when arriving smoothly is enough, a spring when the velocity has to be continuous or pass the target; both only for cameras and effects when the world's hash must be equal on `native` and `web`), `plugins.md` and `CHANGELOG.md`.
- [ ] Check docs. Commit `feat(math): add a damped spring`.

## Task 5: prove the recipes and the branch

- [ ] Nothing builds the recipes automatically. Create a game from the template in the scratchpad, in local mode (`docs/how-to/build-with-an-engine-checkout.md`), with `PLUGINS math physics2d camera2d`. Build the C++ of each of the 11 recipes this plan touches, one at a time where names collide, and run `./oly run --frames 60`. Fix the page when it fails, and commit the fix as `docs(how-to): fix the math recipes`.
- [ ] Run `./spur test`, `PRESET=wasm-debug ./spur test`, `./spur format-check`, `./spur dev python3 -I tools/check_boundaries.py` and the link checker: no problems.
