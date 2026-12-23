# The `math` plugin for gameplay: design

Date: 2026-12-23. Written on `feat/math-plugin` at `1fffaeb`. It extends `2026-12-23-math-and-context-resources-design.md`
(the base), which stays as it is. Input: a study of 2026-12-23 kept outside the repository; what matters of it is here.

Marking: **[user decision]** was approved in the conversation; **[author decision]** was my choice while writing, which the
user may review; **[fact]** was read in the code or measured.

## 1. Intent

A game stops rewriting the small calculations of gameplay: reach a point, wrap at an edge, draw a chance, ease an
animation, follow with a spring, aim ahead of a target.

## 2. Goals, non-goals, anti-goals

Goals: 16 new names and the `Vector2` form of `between`, in the plugin `math`; a recipe that uses each of them.

Non-goals:

- `limitLength`: nothing uses it, and `axis2d` already gives a diagonal of length 1 **[fact]**.
- "In-out" easing (`smoothstep(0, 1, amount)` does it), elastic easing, noise, a gaussian, `Vector3`, TypeScript functions.
- A change to `games/enxame`: its frozen hashes stay out of risk.

Anti-goals: a component or a system in `math`; a dependency on another plugin.

## 3. Approaches

**What proves that a function deserves to be public.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| 1 | a recipe in `docs/how-to/gameplay/` | everything ships now; stage 4 of the mechanics roadmap may ask for changes to the spring or the easing | **chosen [user decision]** |
| 2 | the port of a game (rule 2 of that roadmap) | a safer API; easing, spring and aiming wait | rejected |

For this change, the choice replaces rule 2 of the roadmap.

**Where it lives.** In `math` **[user decision]**: same types, same users, no new dependency. A separate `gameplay` plugin
would only add a name to turn on. It is worth reopening when a function needs `Position`, `Body` or a system.

**Free functions or components (`Spring`, `Tween`) with systems.** Free functions: components would give `math` an order in
the schedule. It is worth reopening when several games repeat the same tween system.

## 4. The functions

"Same bits" is the guarantee of the base spec, §4.

| Header | Function | Contract | Same bits |
|---|---|---|---|
| `curves.hpp` | `moveTowards(from, target, maxDistance)`, `float` | stops exactly at `target`; a negative `maxDistance` is a contract error | yes |
| | `wrap(value, low, high)` | `low` inclusive to `high` exclusive; `low >= high` is a contract error | yes |
| | `fraction(low, high, value)` | the inverse of `mix`, not clamped; `low == high` is a contract error | yes |
| | `remap(value, fromLow, fromHigh, toLow, toHigh)` | `mix` of the `fraction`, not clamped; `fromLow == fromHigh` is a contract error | yes |
| `vector.hpp` | `distanceSquared(from, to)` | no root; for comparisons | yes |
| | `distance(from, to)` | | yes |
| | `moveTowards(from, target, maxDistance)`, `Vector2` | as the `float` form, in a straight line | yes |
| `random.hpp` | `chance(random, probability)` | 0 never happens, 1 always does | yes |
| | `between(random, low, high)`, `Vector2` | draws `x`, then `y` | yes |
| `easing.hpp` | `easeInQuadratic`, `easeOutQuadratic`, `easeInCubic`, `easeOutCubic`, `easeOutBack`, `easeOutBounce` | `amount` is clamped to 0..1; 0 gives exactly 0 and 1 exactly 1 | yes |
| `spring.hpp` | `springStep(frequency, damping, deltaTime)` | coefficients of one step; `frequency > 0` in Hz, `damping` 0..1, `deltaTime >= 0`, or a contract error | no |
| | `advanceSpring(step, value, velocity, target)`, `float` and `Vector2` | changes `value` and `velocity` | no |
| `aiming.hpp` | `interceptTime(offset, targetVelocity, projectileSpeed)` | seconds until the hit, `nullopt` when it never comes; `projectileSpeed <= 0` is a contract error | yes |

- Easing clamps because a timer usually ends a little past its duration; an assert there would stop the game on rounding.
- `springStep` is the exact solution of the damped spring, not an integration, so it is stable for any `deltaTime`. The
  `exp`, `sin` and `cos` run once per step, outside the loop, like `approach`. `SpringStep` is a plain C++ struct outside the
  `.oly`; the game keeps `value` and `velocity` in its own fields, so a save covers them.
- `interceptTime` returns the time, not the point: the game can refuse a shot that outlives its projectile, and the point is
  `offset + targetVelocity * *time`.
- `interceptTime` and the `Vector2` form of `moveTowards` compute in `double`, like `length` **[author decision]**: the
  squares of a `float` may leave its range.

## 5. Corrections to the base

- **Order of draws.** C++ does not fix the order in which the arguments of a call are evaluated, and GCC (`native`) and clang
  (`web`) differ **[fact]**. `f(between(r, 0, 640), between(r, 0, 360))` gives different values in each. The reference says:
  one draw per statement, or inside braces.
- **A contract with asserts off.** `normalize` of a zero vector gives `NaN`, which spreads. The reference recommends
  `normalizeOr` where two points may coincide.
- **`Body`.** Its fields are `velocityX` and `velocityY`, so `vectorOf(body)` does not compile. The reference shows
  `Vector2{body.velocityX, body.velocityY}`.
- `hashUnit(entity, salt)` needs nothing: it already scrambles twice **[fact]**.

## 6. Tests

Expected bits in each suite, run on `native` and `web`, except the spring; a death case per contract error. The values were
computed with the GCC and the Emscripten the repository pins, equal in both **[fact]**. No benchmark: this spec claims no speed.

## 7. Recipes

Updated: `pair-two-queries`, `homing-projectile` and `temporary-status-effect` (chase with `normalizeOr`),
`find-the-nearest-entity`, `keep-inside-the-screen`, `ramp-up-difficulty`, `camera-that-follows`.

New: `lead-a-moving-target` (`interceptTime`), `drop-loot-by-chance` (`chance`, `between`), `animate-with-easing`,
`move-to-a-point` (`moveTowards`, `distance`, `remap`).

The spring and `approach` are for cameras and effects when the world's hash has to be equal on `native` and `web`; the
reference says so.

## 8. Left to the builder

The bodies, the exact text of the asserts and of the pages.
