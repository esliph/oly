# math

[Reference](../../README.md#reference) · [Plugins](README.md)

Numbers a game needs and the engine gives: curves, a `Vector2`, a `Vector3`, a random generator and a hash. Everything is a C++ function on plain values, with no `World`.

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
| C++ namespace and headers | `oly::math`, `oly/math/curves.hpp`, `vector.hpp`, `random.hpp`, `hash.hpp`, `easing.hpp`, `aiming.hpp`, `spring.hpp`, `schema.generated.hpp` |
| install | none: the plugin has no `plugin.hpp`, so `setUpGame` installs nothing |
| qualified names | `math::<Name>` |
| TypeScript module | `math.generated.ts` |
| environments | `native` and `web` |

## Types

```
struct Vector2 { x: f32, y: f32 }
struct Vector3 { x: f32, y: f32, z: f32 }
struct Random { state: u64 }
```

A component or a resource holds any of them as a field, so a save covers it. Any `state` is a valid seed: `math::Random{42}`.

A call whose arguments are all `float`, or of a type from another namespace, needs `oly::math::` or a `using`.

## Curves

`oly/math/curves.hpp`. Angles are radians.

| Function | Result |
|---|---|
| `mix(from, to, amount)` | linear, for `float`, `Vector2` and `Vector3`; `amount` is not clamped. With `amount` 1 the result may differ from `to` in the last bit |
| `saturate(value)` | `value` clamped to 0..1 |
| `smoothstep(low, high, value)` | the cubic from 0 to 1; `low` greater than `high` gives the descending curve. `low == high` is a contract error |
| `moveTowards(from, target, maxDistance)` | `from` moved toward `target` by at most `maxDistance`; on arrival it returns `target` itself. A negative `maxDistance` is a contract error |
| `wrap(value, low, high)` | `value` brought into `low` inclusive to `high` exclusive. `low >= high` is a contract error |
| `fraction(low, high, value)` | the inverse of `mix`, not clamped. `low == high` is a contract error |
| `remap(value, fromLow, fromHigh, toLow, toHigh)` | `mix(toLow, toHigh, fraction(fromLow, fromHigh, value))`, not clamped. `fromLow == fromHigh` is a contract error |
| `approach(rate, deltaTime)` | `1 - exp(-rate * deltaTime)`, the fraction to pass to `mix`; compute it once, outside the loop. A negative argument is a contract error |
| `wrapAngle(angle)` | the same angle in −π..π |
| `turnTowards(angle, target, maxTurn)` | `angle` turned by the shortest way, by at most `maxTurn`. The result is not wrapped to −π..π, so an interpolated angle never jumps. A negative `maxTurn` is a contract error |

`remap` takes five `float`, so swapped arguments compile. For a clamped result, write `mix(80.0f, 200.0f, saturate(fraction(0.0f, 10.0f, wave)))`.

## Easing

`oly/math/easing.hpp`. Each takes `amount`, clamped to 0..1, and gives exactly 0 at 0 and exactly 1 at 1.

| Function | Curve |
|---|---|
| `easeInQuadratic(amount)`, `easeInCubic(amount)` | starts slow |
| `easeOutQuadratic(amount)`, `easeOutCubic(amount)` | ends slow |
| `easeOutBack(amount)` | passes 1 by 10% and comes back |
| `easeOutBounce(amount)` | bounces on 1 |

## Vector2

`oly/math/vector.hpp`.

| Function | Result |
|---|---|
| `vectorOf(value)` | a `Vector2` from any type with `float` members `x` and `y`, such as `essentials2d::Position` or `input::Axis2dState`; a type that also has a `z` does not compile |
| `+`, `-`, `vector * float` | field by field |
| `dot(left, right)`, `length(vector)` | |
| `distanceSquared(from, to)` | the square of the distance, with no square root; for comparisons |
| `distance(from, to)` | |
| `moveTowards(from, target, maxDistance)` | as the `float` form, in a straight line |
| `perpendicular(vector)` | `{-y, x}` |
| `normalize(vector)` | length 1; a vector of length 0 is a contract error |
| `normalizeOr(vector, fallback)` | `fallback` when the length is 0 |
| `rotate(vector, angle)`, `directionOf(angle)`, `angleOf(vector)` | radians, with the sense of `Rotation` |

With asserts off, `normalize` of a vector of length 0 gives `NaN`, which spreads. Use `normalizeOr` where two points may coincide.

The fields of `physics2d::Body` are `velocityX` and `velocityY`, so `vectorOf(body)` does not compile: write `Vector2{body.velocityX, body.velocityY}`.

## Vector3

`oly/math/vector.hpp`, and `mix` in `curves.hpp`. It has no `vectorOf`, no rotation and no TypeScript function.

| Function | Result |
|---|---|
| `+`, `-`, `vector * float` | field by field |
| `dot(left, right)`, `length(vector)` | |
| `cross(left, right)` | right-handed: the cross of the x and y axes is the z axis |
| `normalize(vector)` | length 1; a vector of length 0 is a contract error |

With asserts off, `normalize` of a vector of length 0 gives `NaN`, which spreads.

## Spring

`oly/math/spring.hpp`. A damped spring that pulls a value to a target. The game keeps the value and its velocity in its own fields, so a save covers them.

| Function | Result |
|---|---|
| `springStep(frequency, damping, deltaTime)` | a `SpringStep`, the coefficients of one step; compute it once, outside the loop. `frequency` is in Hz. A `damping` of 0 never stops and one of 1 never passes the target from rest. It is exact, so it is stable for any `deltaTime`. A `frequency` of 0 or less, a `damping` outside 0..1 or a negative `deltaTime` is a contract error |
| `advanceSpring(step, value, velocity, target)` | changes `value` and `velocity` by one step, for `float` and `Vector2` |

Use `approach` when arriving smoothly is enough. Use a spring when the velocity has to be continuous or the value has to pass the target.

## Aiming

`oly/math/aiming.hpp`.

| Function | Result |
|---|---|
| `interceptTime(offset, targetVelocity, projectileSpeed)` | the seconds until a projectile fired now meets the target, or `std::nullopt` when it never does. `offset` is the target minus the shooter. A `projectileSpeed` of 0 or less is a contract error |

The point to aim at is `offset + targetVelocity * *time` from the shooter. The function takes the target's velocity as constant.

## Random

`oly/math/random.hpp`. SplitMix64: 64 bits of state.

| Function | Result |
|---|---|
| `nextBits(random)` | the next 64 bits |
| `unit(random)` | 0 inclusive to 1 exclusive |
| `between(random, low, high)` | `low + (high - low) * unit(random)`; rounding may give `high` |
| `between(random, low, high)` of two `Vector2` | draws `x`, then `y` |
| `chance(random, probability)` | `true` with that probability: 0 never happens, 1 always does. It draws once |
| `below(random, count)` | an integer from 0 to `count - 1`, with a bias of at most `count / 2^32`; `count` 0 is a contract error |

Draw once per statement, or inside braces. C++ does not fix the order in which the arguments of a call are evaluated, so `f(between(random, 0, 640), between(random, 0, 360))` gives different values on `native` and `web`.

There is no global generator. A system that draws takes the resource that holds its `Random` as a write, so it conflicts only with the other users of that resource.

## Hash

`oly/math/hash.hpp`. A number with no state, safe inside `eachParallel`.

| Function | Result |
|---|---|
| `hashUnit(key)` | 0 inclusive to 1 exclusive |
| `hashUnit(entity, salt)` | the same, from the index, the generation and a `uint64_t` `salt`; a restored entity gives the same value |

## Same bits on native and web

Every function above gives the same bits on `native` and `web`, except `approach`, `rotate`, `directionOf`, `angleOf`, `springStep` and `advanceSpring`, which use math functions that differ between the two libraries. When the hash of the world must be equal on `native` and `web`, use `approach` and the spring only for cameras and effects: leave their values out of the hash, and do not let the simulation read them. The guarantee holds for code compiled with `-ffp-contract=off`, which the game's target receives; a library a game adds by itself does not.
