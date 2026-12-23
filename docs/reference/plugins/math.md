# math

[Reference](../../README.md#reference) · [Plugins](README.md)

Numbers a game needs and the engine gives: curves, a `Vector2`, a random generator and a hash. Everything is a C++ function on plain values, with no `World`.

## Turn it on

`PLUGINS math` in `oly_add_game` ([CMake](../cmake.md)). It depends on no other plugin, so a 2D and a 3D game use it.

```cmake
oly_add_game(<target>
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${gameSources}
  DEPENDS ecs app input native_host
  PLUGINS math)
```

| | |
|---|---|
| CMake target | `oly::math`, an `INTERFACE` library |
| C++ namespace and headers | `oly::math`, `oly/math/curves.hpp`, `vector.hpp`, `random.hpp`, `hash.hpp`, `schema.generated.hpp` |
| install | none: the plugin has no `plugin.hpp`, so `setUpGame` installs nothing |
| qualified names | `math::<Name>` |
| TypeScript module | `math.generated.ts` |
| environments | `native` and `web` |

## Types

```
struct Vector2 { x: f32, y: f32 }
struct Random { state: u64 }
```

A component or a resource holds either as a field, so a save covers it. Any `state` is a valid seed: `math::Random{42}`.

A call whose arguments are all `float`, or of a type from another namespace, needs `oly::math::` or a `using`.

## Curves

`oly/math/curves.hpp`. Angles are radians.

| Function | Result |
|---|---|
| `mix(from, to, amount)` | linear, for `float` and `Vector2`; `amount` is not clamped. With `amount` 1 the result may differ from `to` in the last bit |
| `saturate(value)` | `value` clamped to 0..1 |
| `smoothstep(low, high, value)` | the cubic from 0 to 1; `low` greater than `high` gives the descending curve. `low == high` is a contract error |
| `approach(rate, deltaTime)` | `1 - exp(-rate * deltaTime)`, the fraction to pass to `mix`; compute it once, outside the loop. A negative argument is a contract error |
| `wrapAngle(angle)` | the same angle in −π..π |
| `turnTowards(angle, target, maxTurn)` | `angle` turned by the shortest way, by at most `maxTurn`. The result is not wrapped to −π..π, so an interpolated angle never jumps. A negative `maxTurn` is a contract error |

## Vector2

`oly/math/vector.hpp`.

| Function | Result |
|---|---|
| `vectorOf(value)` | a `Vector2` from any type with `float` members `x` and `y`, such as `essentials2d::Position` or `input::Vector2`; a type that also has a `z` does not compile |
| `+`, `-`, `vector * float` | field by field |
| `dot(left, right)`, `length(vector)` | |
| `perpendicular(vector)` | `{-y, x}` |
| `normalize(vector)` | length 1; a vector of length 0 is a contract error |
| `normalizeOr(vector, fallback)` | `fallback` when the length is 0 |
| `rotate(vector, angle)`, `directionOf(angle)`, `angleOf(vector)` | radians, with the sense of `Rotation` |

## Random

`oly/math/random.hpp`. SplitMix64: 64 bits of state.

| Function | Result |
|---|---|
| `nextBits(random)` | the next 64 bits |
| `unit(random)` | 0 inclusive to 1 exclusive |
| `between(random, low, high)` | `low + (high - low) * unit(random)`; rounding may give `high` |
| `below(random, count)` | an integer from 0 to `count - 1`, with a bias of at most `count / 2^32`; `count` 0 is a contract error |

There is no global generator. A system that draws takes the resource that holds its `Random` as a write, so it conflicts only with the other users of that resource.

## Hash

`oly/math/hash.hpp`. A number with no state, safe inside `eachParallel`.

| Function | Result |
|---|---|
| `hashUnit(key)` | 0 inclusive to 1 exclusive |
| `hashUnit(entity, salt)` | the same, from the index, the generation and a `uint64_t` `salt`; a restored entity gives the same value |

## Same bits on native and web

Every function above gives the same bits on `native` and `web`, except `approach`, `rotate`, `directionOf` and `angleOf`, which call math functions that differ between the two libraries. The guarantee holds for code compiled with `-ffp-contract=off`, which the game's target receives; a library a game adds by itself does not.
