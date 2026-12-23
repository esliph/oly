# Stage 1 — the `math` plugin and resources in the contexts — design

Date: 2026-12-23. Written on `develop` at `056bbca`. Stage 1 of `2026-12-22-game-mechanics-roadmap-design.md`.

Marking: **[user decision]** was decided in the conversation; **[agreed]** was proposed by the author and accepted by the
user as part of the whole design; **[author decision]** was my choice while writing, which the user may review;
**[fact]** was read in the code.

## 1. Intent

A game stops rewriting the same base (curves, a 2D vector, a random generator, a hash) and stops passing the `World`
through `userData` to reach a resource from a handler.

## 2. Goals, non-goals, anti-goals

Goals:

- The engine plugin `math`, on `native` and `web`, usable in a 2D and in a 3D game.
- `resource<T>()` and `tryResource<T>()` in handlers, tasks and state hooks.
- `pulsar` ported, with its own `random.hpp` deleted.

Non-goals:

- Value noise, a gaussian, `Vector3`, and a vector type in place of the `x` and `y` of `Position`.
- Resources in TypeScript: it cannot read or write one today (`docs/reference/limits.md`), and that stays.
- The same bits from `sin`, `cos`, `exp` and `atan2` on `native` and `web`.

Anti-goals:

- One global generator: every system that draws a number would conflict with the others.
- `math` depending on `essentials2d` or on any other plugin.

## 3. Approaches

**How `Vector2` meets `Position`.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| 1 | `vectorOf(value)`, for any type with `x` and `y` | explicit, and the compiler still refuses to mix types; the result is written back field by field | **chosen [user decision]** |
| 2 | operators over any type with `x` and `y` | shortest; accepts `Position + Scale`, and needs a `using` in each file | rejected |
| 3 | only `Vector2{position.x, position.y}` | smallest API; keeps the repetition | rejected |

**Which functions give the same bits on `native` and `web`.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | only those over integers, basic operations, `sqrt` and `remainder` | small and fast; four functions stay out | **chosen [user decision]** |
| B | own `sin`, `cos`, `exp` and `atan2` | every function is in; the engine maintains their precision and speed, and the transforms use `std::cos` anyway (`plugins/essentials2d/native/src/compose.hpp:12`) | rejected |
| C | no guarantee | nothing to test; loses the one of `Random`, which is cheap | rejected |

## 4. The plugin `math`

`plugins/math/`: a `math.oly` and headers, no system and no install, like `shapes2d`. Namespace `oly::math`.

```
struct Vector2 { x: f32, y: f32 }
struct Random { state: u64 }
```

Both are schema structs, so a component or a resource holds them as a field and the save covers them. Operations are free
functions **[agreed]**.

| Function | Result |
|---|---|
| `mix(from, to, amount)` | linear, for `float` and `Vector2`; `amount` is not clamped |
| `saturate(value)` | `value` clamped to 0..1 |
| `smoothstep(low, high, value)` | the cubic from 0 to 1; `low` greater than `high` gives the descending curve |
| `approach(rate, deltaTime)` | `1 - exp(-rate * deltaTime)`, the fraction to pass to `mix`. It returns the fraction, not the value, so a system computes `exp` once, outside its loop |
| `wrapAngle(angle)` | the same angle in −π..π |
| `turnTowards(angle, target, maxTurn)` | `angle` turned by the shortest way, by at most `maxTurn` |
| `vectorOf(value)` | a `Vector2` from any type with `float` members `x` and `y`; a type that also has a `z` does not compile |
| `+`, `-`, `*` by a `float` | on `Vector2` |
| `dot`, `length`, `perpendicular` | `perpendicular({x, y})` is `{-y, x}` |
| `normalize(vector)` | length 1 |
| `normalizeOr(vector, fallback)` | `fallback` when the length is 0 |
| `rotate(vector, angle)`, `directionOf(angle)`, `angleOf(vector)` | radians, with the sense of `Rotation` |
| `nextBits(random)` | the next 64 bits |
| `unit(random)` | 0 inclusive to 1 exclusive |
| `between(random, low, high)` | `low + (high - low) * unit(random)`; rounding may give `high` |
| `below(random, count)` | an integer from 0 to `count - 1`; the bias, at most `count / 2^32`, is documented |
| `hashUnit(key)`, `hashUnit(entity, salt)` | 0 inclusive to 1 exclusive, with no state, safe inside `eachParallel` |

- The generator is SplitMix64 **[agreed]**: 64 bits of state, any seed is valid, and `pulsar` already uses it. `unit`
  takes the high 24 bits, which a `float` holds exactly. The hash uses the same finalizer.
- `hashUnit(entity, salt)` uses the index and the generation, which a restore keeps.
- Contract errors stop with `OLY_ASSERT` **[author decision]**: `normalize` of a vector of length 0, `smoothstep` with
  `low == high`, `below` with `count == 0`, `turnTowards` with a negative `maxTurn`, `approach` with a negative argument.
- `vectorOf` refuses a `z` so that a 3D position does not lose it in silence **[author decision]**.
- `input::Vector2` stays as it is: `input` is in the core and cannot depend on a plugin. `vectorOf` accepts it.
- A call whose arguments are all `float`, or of a type from another namespace, needs `oly::math::` or a `using`.

**The guarantee.** Every function above gives the same bits on `native` and `web`, except `approach`, `rotate`,
`directionOf` and `angleOf`. It holds for code compiled with `-ffp-contract=off`, which the game's target receives
(`cmake/OlyGame.cmake:194`) **[fact]**; a library a game adds by itself does not. The reference page says both.

## 5. Resources in the contexts

`EngineContext` gets `T& resource<T>()` and `T* tryResource<T>()`, which forward to the calls of the same names on the
`World`, with the same `OLY_ASSERT` when `resource` finds nothing.

It needs no declared access **[fact]**: the only class derived from `EngineContext` is `DirectContext`, the base of the
handler, task and hook contexts, and those run outside the systems. `insertResource` stays out, since resources are
inserted at setup **[author decision]**.

## 6. Tests

- `math`: a suite per group (curves, vector, random, hash) and a death case for each `OLY_ASSERT` of §4.
- The guarantee: expected bit patterns written in the test, run on `native` and on `web`.
- `Random`: known values of SplitMix64, and the same sequence after a save and a restore.
- Contexts: read and write a resource from a handler, a task and a hook; `tryResource` with none; `resource` with none as
  a death case.

No benchmark: the functions are inline and replace the same formulas in the games, and this spec claims no speed.

## 7. Documentation

- New: `docs/reference/plugins/math.md`, with its rows in the indexes and in the architecture tables.
- Changed: the contexts in `docs/reference/cpp/engine-and-systems.md`; `docs/how-to/gameplay/random-spawn-positions.md`,
  which uses `std::minstd_rand` today; the glossary; `## Unreleased` of `CHANGELOG.md`.

## 8. Closing the stage

`pulsar` is ported outside this repository, and no file here names it apart from the specs:

- `Round.random` becomes `math::Random`, and `random.hpp` is deleted, `seedOf` included.
- `shatter` draws from the generator of `Round` through `context.resource`.
- The three `1 - exp(-rate * dt)` or `exp` sites are reviewed: those that compute the fraction use `approach`.
- It builds, its tests pass and it runs.

Its random sequence may change, since `shatter` now advances the generator of `Round`: accepted, the roadmap does not
keep the look of an experiment.

## 9. Left to the builder

The split into headers, `constexpr` and `noexcept`, the exact text of the assert messages, and the type of `salt`.
