# The `crowd2d` plugin: design

Date: 2026-12-23. Written on `develop` at `03d0a0f`. Stage 5 of `2026-12-22-game-mechanics-roadmap-design.md` (the roadmap).

Marking: **[user decision]** was approved in the conversation; **[author decision]** was my choice while writing, which the
user may review; **[fact]** was read in the code or measured; **[hypothesis]** needs a measurement.

## 1. Intent

A game with many agents finds the neighbours of each one fast, and makes them separate, group and chase, without writing its
own grid. Pulsar, ladeira, abisso and abissal each wrote one **[fact]**.

## 2. Goals, non-goals, anti-goals

Goals:

- `PointGrid<T>`: a grid of points rebuilt each step. The game chooses what a neighbour carries.
- Separation, alignment and cohesion over the neighbours found.
- A how-to that uses the three and shows the chase, and a benchmark in the repository.

Non-goals:

- Shapes, raycasts and contacts: `physics2d::ColliderIndex` answers them and does not change.
- A component, a system or a phase: the game writes the short system that fills the grid.
- A function for the chase: `math::normalizeOr` and `math::approach` already do it. The how-to shows it.
- A "nearest" query, pathfinding, obstacles, 3D, TypeScript.
- A grid that is updated in place, or built in parallel: building 26 000 points costs 0.14 to 0.28 ms **[fact, §3]**.
- A limit of neighbours per search (§6).

Anti-goals: a game concept in the plugin; a dependency on `physics2d`; a neighbour type that the plugin fixes.

## 3. The measurement that chose a new structure

The roadmap asked for a benchmark first. The rule agreed before it ran **[user decision]**: a guide is enough if
`ColliderIndex` costs up to 2 times the grid; above that, the stage delivers a structure.

Throwaway benchmark, `release`, Docker on WSL2, 12 CPUs, 5 repetitions. Agents at uniform random places, every `Position`
written in every step, separation and alignment within a radius of 30. Median of the whole fixed step, in ms:

| agents | neighbours | threads | no search | grid | `ColliderIndex`, best cell size | ratio |
|---|---|---|---|---|---|---|
| 3 000 | 8 | 1 | 0.01 | 0.39 | 1.75 | 4.5 |
| 3 000 | 32 | 1 | 0.01 | 1.11 | 4.50 | 4.0 |
| 26 000 | 8 | 1 | 0.05 | 4.28 | 24.5 | 5.7 |
| 26 000 | 32 | 1 | 0.05 | 10.5 | 66.6 | 6.3 |
| 3 000 | 8 | 8 | 0.16 | 0.34 | 1.21 | 3.5 |
| 3 000 | 32 | 8 | 0.17 | 0.64 | 2.55 | 4.0 |
| 26 000 | 8 | 8 | 0.26 | 1.17 | 7.06 | 6.0 |
| 26 000 | 32 | 8 | 0.25 | 2.36 | 15.5 | 6.6 |

- **[fact]** Both sides found the same number of neighbours. `ColliderIndex` had its cheapest setup: circles of radius 0.001,
  a mask that accepts no pair, `Sensor`.
- **[fact]** The noise is high: a coefficient of variation up to 36 % in these rows, and higher in a second run with 8
  threads. In that second run the ratio went from 3.1 to 5.9, so the verdict holds and the decimals do not.
- **[fact]** At 1 thread the query alone, with no read of the neighbour's data, takes most of the cost of `ColliderIndex`.
- **[fact]** At 1 thread, reading the velocity through `Lookup` instead of from the grid made the grid's step 1.3 to 1.6 times
  slower. So the data of the neighbour goes in the grid.
- **[fact]** Filling and building the grid with 26 000 agents, the step with it minus the step with no search, took 0.14 to
  0.28 ms.

## 4. Approaches

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | plugin `crowd2d`: types and functions, the game owns the grid | several grids and any neighbour data; the game writes the system that fills it and its order | **chosen [user decision]** |
| B | the same grid inside `physics2d` | no new plugin; pulsar does not use `physics2d` and would turn on collision for a grid | rejected |
| C | a plugin with a component `Agent` and a system that builds the grid | least code in the game; one grid and fixed neighbour data, while the four games store four different sets | rejected |

## 5. Shape of the plugin

`plugins/crowd2d/`, target `oly::crowd2d`, namespace `oly::crowd2d`. Headers only: no `.oly`, no `plugin.hpp`, no install. It
depends on `core` and on the plugin `math`, plus `ecs` and `app` in tests if they need it. It builds on `native` and `web`.

| Header | Holds |
|---|---|
| `oly/crowd2d/point_grid.hpp` | `PointGrid<T>` |
| `oly/crowd2d/flocking.hpp` | `separation`, `Flock` |

## 6. `PointGrid<T>`

`T` is a trivially copyable struct with `float x` and `float y`; a type with a `z` does not compile, as in `math::vectorOf`.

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
| `explicit PointGrid(float cellSize)` | finite and greater than 0, or a contract error. About the usual search radius; it changes the speed, never which points are found |
| `void clear()` | removes every point and keeps the memory |
| `void add(const T& point)` | `x` and `y` finite and within 2^30 cells of the origin, or a contract error |
| `void build()` | makes the added points searchable. No allocation once warm |
| `void forEachWithin(const math::Vector2& center, float radius, F&& visit) const` | calls `visit(const T&)` once for each point at a distance `<= radius`, the agent itself included |
| `uint32_t size() const` | the points of the last `build` |

- **Order of calls.** `clear`, `add` for each agent, `build`, then searches. A search between an `add` or a `clear` and the
  next `build` is a contract error. A grid that was never filled answers with nothing.
- **Search arguments.** `center` finite and within the same range as a point, `radius` finite and `>= 0`, or a contract error.
  A radius larger than a cell is valid and visits more cells.
- **Exact distance.** The grid filters by distance, so the game does not. A point on the border counts, at any `cellSize` and
  far from the origin: the search covers one more cell where rounding could lose it.
- **Order of visits.** Unspecified, and the same for the same sequence of calls and the same `cellSize`, on `native` and
  `web`. A query iterates in the same order on any thread count and after a restore **[fact]**, so a sum of `float` over the
  neighbours repeats.
- **Threads.** Searches are `const` and share nothing: any number at once, `eachParallel` included. The rest is for one thread.
- **Save.** The grid is not in a save. A game builds it in each step before it reads it, so a restored game needs nothing.
- **Dead entities.** An entity destroyed after `build` is still in the grid. The game checks before it reads its components.

**No limit of neighbours [author decision].** Abisso and abissal read only part of the neighbours of a dense cell **[fact]**.
The plugin has no such search: its gain is not measured, it changes how the crowd moves, since the separation is a sum, and
the port that closes the stage does not need it. It is worth reopening when a port of abissal misses its frame time without it.

**The table [author decision].** Counting sort into a table of cells whose sides are powers of two, with about as many cells
as points. The column is the cell coordinate modulo the width, and the row the same with the height. Two far cells may share a
place, and the distance filter drops the extra points. A search at least as wide as the table visits each place once.

- The memory follows the number of points, not the size of the world. One agent that escapes far away costs nothing.
- The world needs no declared limits, unlike the four grids of the experiments.
- **[hypothesis]** It costs about the same as the grid of §3, which fits its cells to the bounds of the points. The benchmark
  runs both with no engine: one `build` and one search per agent, 26 000 agents, 1 thread, median of 10 repetitions, with 8
  and with 32 neighbours. If the table is more than 1.2 times slower in both, the plugin uses the bounds instead, with at most
  4 cells per point (and never under 64): above that, the cells double in size until they fit. The public contract is the same.
  This check comes before the rest of the plugin is built on the table.

## 7. Separation, alignment and cohesion

```cpp
Vector2 separation(const Vector2& self, const Vector2& other, float reach);
```

The push of `other` on `self`: away from it, with length 1 at distance 0 falling in a straight line to 0 at `reach`, and zero
beyond. This is the formula of pulsar, ladeira and abisso **[fact]**. Two agents at the same point give zero, since there is no
direction. `reach` not greater than 0 is a contract error.

`Flock` adds up the neighbours of one agent:

| Member | Contract |
|---|---|
| `Flock(const Vector2& position, const Vector2& velocity, float separationReach)` | the agent; `separationReach` greater than 0, or a contract error |
| `void add(const Vector2& position, const Vector2& velocity)` | one neighbour. The game skips the agent itself |
| `Vector2 separation() const` | the sum of `separation` over the neighbours |
| `Vector2 alignment() const` | the mean velocity of the neighbours minus the agent's; zero with no neighbour |
| `Vector2 cohesion() const` | the mean position of the neighbours minus the agent's; zero with no neighbour |
| `uint32_t count() const` | the neighbours added |

The game multiplies each by its own weight and adds the result to its velocity. A game that only separates calls the free
function, which takes a reach for each pair, as pulsar needs.

The functions use only sums, products and square roots, so they give the same bits on `native` and `web`, like the functions
of `math` that promise it.

## 8. How a game uses it

```cpp
void fillGrid(Query<const Position, const Body, With<game::Fish>> fish, Res<PointGrid<Neighbour>> grid) {
  grid->clear();
  fish.each([&](Entity entity, const Position& position, const Body& body) {
    grid->add({position.x, position.y, body.velocityX, body.velocityY, entity});
  });
  grid->build();
}

void steerFish(Query<const Position, Body, With<game::Fish>> fish, Res<const PointGrid<Neighbour>> grid, const StepInfo& step) {
  fish.eachParallel([&, deltaTime = step.fixedDeltaTime](BlockContext<NoOutput>&, Entity self, const Position& position, Body& body) {
    const Vector2 center = vectorOf(position);
    Flock flock(center, Vector2{body.velocityX, body.velocityY}, PersonalSpace);

    grid->forEachWithin(center, SightRadius, [&](const Neighbour& other) {
      if (other.entity != self) {
        flock.add(vectorOf(other), Vector2{other.velocityX, other.velocityY});
      }
    });

    const Vector2 change = flock.separation() * 900.0f + flock.alignment() * 3.4f + flock.cohesion() * 2.0f;

    body.velocityX += change.x * deltaTime;
    body.velocityY += change.y * deltaTime;
  });
}
```

The copy in the grid is also what lets `steerFish` write `Body` in parallel: it never reads the live `Body` of another agent.

## 9. Tests

- Against a loop over every point: the same set, over random scenes, several `cellSize`, radii below and above a cell, negative
  coordinates, a point on the border, a point very far away, zero and one point, every point at one place.
- Each point is visited once when the search is wider than the table.
- The same sequence of calls gives the same order; a rebuild with fewer points keeps none of the old ones.
- `separation` and `Flock`: expected bits on `native` and `web`, with zero neighbours and with two agents at one point.
- One crowd through the engine: the world's hash is equal with 1 and 8 threads, and after a save and a restore.
- A death case for each contract error.

## 10. Benchmark

`plugins/crowd2d/native/bench/`: `build` and `forEachWithin`, with the agents and neighbours of §3, against the
grid by bounds. The record goes in `docs/reference/benchmarks/crowd2d/`, with the comparison of §3 copied as measured once, with
its method. The committed benchmark does not depend on `physics2d`.

## 11. Documentation

- `docs/reference/plugins/crowd2d.md`, and the rows that `add-plugin` lists.
- `docs/how-to/gameplay/crowd-that-separates.md`: pulsar's case first (chase and separate), then the full flock.
- `find-the-nearest-entity.md` and the page of `physics2d` say when to use each: `ColliderIndex` for shapes and rays, the grid
  for many agents that look at each other.
- Glossary and `CHANGELOG.md`.

## 12. Closing the stage

Rule 2 of the roadmap: `pulsar` uses `PointGrid` and `separation`, and its `spatial_grid.*` and their test are deleted. The port
happens outside this repository. The shockwave of pulsar searches the whole arena, which tests the wide search.

## 13. Left to the builder

The bodies, how the search covers the rounding of the border, the split of a row that wraps in the table, and the texts of
the asserts and of the pages.
