# crowd2d

[Reference](../../README.md#reference) · [Plugins](README.md)

A grid of points that finds the neighbours of many agents, and the functions that make them separate, align and group. The game owns the grid, chooses what a neighbour carries and writes the system that fills it.

## Turn it on

`PLUGINS crowd2d` in `oly_add_game` ([CMake](../cmake.md)). It brings `math`.

```cmake
oly_add_game(<target>
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${gameSources}
  DEPENDS ecs app input native_host
  PLUGINS crowd2d)
```

| | |
|---|---|
| CMake target | `oly::crowd2d`, an `INTERFACE` library |
| C++ namespace and headers | `oly::crowd2d`, `oly/crowd2d/point_grid.hpp`, `flocking.hpp` |
| install | none: the plugin has no `plugin.hpp`, so `setUpGame` installs nothing |
| schema | none: it has no `.oly`, so it has no TypeScript form |
| environments | `native` and `web` |

## `PointGrid<T>`

`T` is what a neighbour carries: a trivially copyable and default constructible struct with `float x` and `float y`. A type with a `z` does not compile, as in `math::vectorOf`.

```cpp
struct Neighbour {
  float x;
  float y;
  float velocityX;
  float velocityY;
  oly::ecs::Entity entity;
};

world.insertResource(oly::crowd2d::PointGrid<Neighbour>{30.0f});
```

| Member | Contract |
|---|---|
| `explicit PointGrid(float cellSize)` | finite and above 0, or a contract error. About the usual search radius; it changes the speed, never which points are found |
| `void clear()` | removes every added point and keeps the memory |
| `void add(const T& point)` | `x` and `y` finite and within 2^30 cells of the origin, or a contract error |
| `void build()` | makes the added points searchable. It allocates nothing once the grid has held as many points |
| `void forEachWithin(const math::Vector2& center, float radius, F&& visit) const` | calls `visit(const T&)` once for each point at a distance `<= radius`, the agent itself included |
| `uint32_t size() const` | the points of the last `build` |

- **Order of calls.** `clear`, `add` for each agent, `build`, then searches. A search between an `add` or a `clear` and the next `build` is a contract error. A grid that was never filled answers with nothing. Without a `clear`, a `build` also holds the points added before.
- **Search arguments.** `center` finite and within the same range as a point, `radius` finite and at least 0, or a contract error. A radius larger than a cell is valid and visits more cells.
- **Exact distance.** The grid filters by distance, so the game does not. A point on the border counts, at any `cellSize` and far from the origin.
- **Order of visits.** Unspecified, and the same for the same sequence of calls and the same `cellSize`, on `native` and `web`. A query iterates in the same order on any thread count and after a restore, so a sum of `float` over the neighbours repeats.
- **Threads.** Searches share nothing: any number run at once, `eachParallel` included. The other members are for one thread.
- **Save.** The grid is not in a save. A game builds it in each step before it reads it, so a restored game needs nothing.

## Separation, alignment and cohesion

`oly/crowd2d/flocking.hpp`.

```cpp
math::Vector2 separation(const math::Vector2& self, const math::Vector2& other, float reach);
```

The push of `other` on `self`: away from it, with length 1 at distance 0, falling in a straight line to 0 at `reach`, and zero beyond. Two agents at the same point give zero, since there is no direction. A `reach` not above 0 is a contract error.

`Flock` adds up the neighbours of one agent.

| Member | Contract |
|---|---|
| `Flock(const math::Vector2& position, const math::Vector2& velocity, float separationReach)` | the agent; `separationReach` above 0, or a contract error |
| `void add(const math::Vector2& position, const math::Vector2& velocity)` | one neighbour. The game skips the agent itself |
| `math::Vector2 separation() const` | the sum of `separation` over the neighbours |
| `math::Vector2 alignment() const` | the mean velocity of the neighbours minus the agent's; zero with no neighbour |
| `math::Vector2 cohesion() const` | the mean position of the neighbours minus the agent's; zero with no neighbour |
| `uint32_t count() const` | the neighbours added |

The game multiplies each result by its own weight and adds it to its velocity. A game that only separates calls the free function, which takes a reach for each pair.

The functions use only sums, products, divisions and square roots, so they give the same bits on `native` and `web`.

## Limits

- It is 2D and C++ only.
- There is no "nearest" query.
- A search has no limit of neighbours: in a dense cell it visits every one.
- An entity destroyed after `build` stays in the grid until the next `build`. Check that it is alive before you read its components.
- A long, narrow world is slower than a square one, and the narrower it is the slower. Against a grid whose cells cover the bounds of the points, with up to 26 000 agents a step costs up to 2 times as much in a strip 6 cells high and up to 5 times as much in a strip one cell high, such as a single lane ([benchmark record](../benchmarks/crowd2d/README.md)).
