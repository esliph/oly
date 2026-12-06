# Queries in C++

[Reference](../../README.md#reference) · Concept: [Queries](../../explanation/concepts/queries.md) · TypeScript: [Queries in TypeScript](../typescript/queries.md)

Headers: `oly/ecs/query.hpp` for `Query`, `With` and `Without`, `oly/ecs/world.hpp` for `World::query`, and `oly/app/system_parameters.hpp` for the `Query` a system declares and `oly/app/context.hpp` for the context methods. What you may do while a query iterates: [Rules while iterating](../../explanation/concepts/queries.md#rules-while-iterating). Ready patterns: [Gameplay recipes](../../how-to/gameplay-recipes.md#count-entities).

## The query spec

### `World::query`

```cpp
template <class... Ts, class... Filters>
Query<Ts...>& query(Filters... filters);
```

`EngineContext::query` has the same signature and forwards to the `World`, so `context.query` works in a handler, task or state hook. A system declares `oly::app::Query<Ts..., Filters...>` as a parameter instead, and the engine resolves it once ([System parameters](engine-and-systems.md#system-parameters)). The component types are template parameters: `const T` is read-only and `T` is read and write. A tag in the list is a compile error (`tag in Query<Ts...> is not allowed; use With<Tag>/Without<Tag> (R-QY-2)`), and so is a reference or `volatile` type (`Query<Ts...> accepts only T or const T`).

Queries are **cached**. Asking for the same `Ts` and filters returns the same `Query` object, and the engine keeps its list of matching tables up to date as new archetypes appear. Calling `context.query` in a handler every step is cheap. The `Query` is valid while its `World` exists.

```cpp
void integrate(oly::app::Query<Position, const Velocity, oly::ecs::With<Enemy>, oly::ecs::Without<Frozen>> bodies, const oly::app::StepInfo& step) {
  const float deltaTime = step.fixedDeltaTime;

  bodies.each([deltaTime](Position& position, const Velocity& velocity) {
    position.x += velocity.x * deltaTime;
    position.y += velocity.y * deltaTime;
  });
}

OLY_SYSTEM(integrate);
```

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&integrate>(oly::app::Update{}, "integrate");
```

**On the web**, the client registers it by name: [TypeScript](../typescript/engine-and-systems.md#c-systems-handlers-and-hooks).

### `With` and `Without`

```cpp
template <class... Us>
struct With {};
template <class... Us>
struct Without {};
```

They filter without giving you data, so they accept tags. `With<Enemy>{}` visits every entity that has `Enemy` and `Without<Frozen>{}` skips the frozen ones, whatever data you read. Both are optional.

| Parameter | Gives you | Accepts tags? |
|---|---|---|
| `const T` in the template list | a read-only reference | no |
| `T` in the template list | a read-write reference | no |
| `With<T...>{}` | only filtering | yes |
| `Without<T...>{}` | only filtering | yes |

### `Changed`

```cpp
template <class T>
struct Changed {};
```

Keeps only the rows whose `T` [changed](../glossary.md) since a given tick. It matches like `With<T>` (the query does not have to iterate `T`), `T` is a data component, not a tag, and a query takes at most one `Changed`. It is part of the query's key.

A table whose largest `T` tick is not newer than the given `lastRun` is skipped without visiting its rows. `Changed<T>` filters rows, not spans: `each`, `eachIn` and `eachParallel` honor it, while `eachBlock`, `eachBlockIn`, `eachBlockParallel`, `single` and `trySingle` on a query that has one are a contract error (`OLY_ASSERT`; in a system's `Query` they do not compile).

```cpp
const oly::ecs::ChangeTicks ticks{world.changeTick(), lastRun};
moved.each(ticks, [&](oly::ecs::Entity entity, const Position& position) {
  index.update(entity, position);
});   // moved: Query<const Position>, built with Changed<Position>{}
```

### What marks a component as changed

A row is marked, in every column it has, when it enters a table (spawn, a move between tables with `add` or `remove` of another component, `restore`), and a component is marked when it is written in place. A mutable iteration (`T`, not `const T`) marks the columns it hands out for every row it visits, before the callback; a `const T` column is never marked. `get<T>` and `tryGet<T>` mark; `get<const T>` and `tryGet<const T>` do not. `QueryById` marks its write columns.

## Iterate

Entities with the same components live together in a **table** (one per archetype).

### `Query::each`

```cpp
template <class F>
void each(F&& callback);
```

Calls `callback(Ts&...)` or `callback(Entity, Ts&...)` once per entity. Add `oly::ecs::Entity` as the first parameter when you need the handle. While it runs, the `World` counts as iterating.

```cpp
healths.each([&](oly::ecs::Entity entity, const Health& health) {
  if (health.value <= 0) {
    commands.destroy(entity);
  }
});   // healths: Query<const Health>, commands: Commands
```

Every iteration method has an overload taking `const ChangeTicks& ticks` first (`each`, `eachBlock`, `single`, `trySingle`, `collectBlocks`, `eachIn`, `eachBlockIn`): `ticks.current` is the tick the visited rows are marked with and `ticks.lastRun` is what `Changed<T>` compares against. The form without ticks marks with `World::changeTick()` and uses a `lastRun` of 0, so a `Changed<T>` keeps every row. A system's `Query` passes its own ticks (see [Engine and systems](engine-and-systems.md#change-ticks-of-a-system)): `Query<const Health, ecs::Changed<Health>>` visits the rows whose `Health` changed since the system last ran, and `Changed<T>` declares a read of `T`, because the filter reads the ticks a writer of `T` writes. `eachBlock`, `eachBlockParallel`, `single` and `trySingle` do not compile on a `Query` that has a `Changed`. `Lookup<T>::changed(entity)` answers the same for one entity (`OLY_ASSERT` if it is dead or lacks `T`); `Lookup<T>::get` marks with the system's tick and `Lookup<const T>` never marks.

### `Query::eachBlock`

```cpp
template <class F>
void eachBlock(F&& callback);
```

Calls `callback(std::span<Ts>...)` once per table that has rows, with a span per component (`std::span<const T>` for `const T`). Use it for whole-column loops the compiler can vectorize. `each` and `eachBlock` read and write the stored columns directly: there is no copy.

```cpp
bodies.eachBlock([](std::span<Position> positions, std::span<const Velocity> velocities) {
  for (size_t row = 0; row < positions.size(); ++row) {
    positions[row].x += velocities[row].x;
  }
});
```

### Row blocks (engine level)

```cpp
struct RowBlock { uint32_t table; uint32_t firstRow; uint32_t rowCount; };

void collectBlocks(uint32_t blockRows, std::vector<RowBlock>& blocks) const;
template <class F> void eachIn(const RowBlock& block, F&& callback);
template <class F> void eachBlockIn(const RowBlock& block, F&& callback);
std::span<const Entity> entitiesOf(const RowBlock& block) const;
[[nodiscard]] detail::IterationGuard iterationGuard();
```

`collectBlocks` empties `blocks`, then cuts each non-empty table into blocks of at most `blockRows` rows, tables in the order the query matched them and rows in order. `eachIn` and `eachBlockIn` run `each` and `eachBlock` on one block; the caller holds the `iterationGuard()` for as long as it uses them. These are the pieces the engine builds a parallel query from: a game calls `eachParallel`, not these.

## Iterate in parallel

Headers: `oly/app/parallel.hpp` for `BlockContext`, `BlockOutputs`, `BlockCommands`, `NoOutput` and `ParallelBlockRows`; the two methods are on the `Query` a system declares, and on no other query.

A parallel loop cuts the rows of the query into **blocks** of at most `ParallelBlockRows` rows (tables in matched order, rows in order) and runs the blocks on the `Engine`'s threads ([Threads](engine-and-systems.md#threads)). The blocks are the same on one thread and on many, and what a block records is joined in block order after the loop, so the result does not depend on `EngineConfig::threadCount`. In a `Render` system, and with `threadCount` 1, the blocks run in order on the calling thread.

### `Query::eachParallel`

```cpp
template <class Output = NoOutput, class F>
BlockOutputs<Output> eachParallel(F&& callback);
```

Calls `callback(BlockContext<Output>&, Ts&...)` or `callback(BlockContext<Output>&, Entity, Ts&...)` once per row. Returns what the blocks passed to `block.output`.

```cpp
struct Respawn {
  Position* position;
};

void wrapAround(oly::app::Query<Position> positions, oly::app::Res<Draws> draws) {
  oly::app::BlockOutputs<Respawn> respawns = positions.eachParallel<Respawn>([](oly::app::BlockContext<Respawn>& block, Position& position) {
    if (position.x > 100.0f) {
      block.output(Respawn{&position});

      return;
    }

    position.x += 1.0f;
  });

  respawns.each([&](const Respawn& respawn) {
    respawn.position->x = static_cast<float>(draws->next++);   // one thread, in block order
  });
}
```

### `Query::eachBlockParallel`

```cpp
template <class Output = NoOutput, class F>
BlockOutputs<Output> eachBlockParallel(F&& callback);
```

Calls `callback(BlockContext<Output>&, std::span<Ts>...)` once per block, with a span per component.

### `BlockContext`

| Member | What it does |
|---|---|
| `entities()` | the entities of the block's rows, in row order |
| `index()` | the block's position in block order, from 0 |
| `commands()` | a `BlockCommands`: `add`, `remove`, `destroy`, `addById`, `removeById` on entities that exist. There is no `spawn`: reserving an index writes the entity store the other blocks read |
| `emit(event)` | an event of a type declared in the `Engine` (`OLY_ASSERT` otherwise) |
| `output(value)` | records a value for `BlockOutputs` (only when `Output` is not `NoOutput`; `Output` must be trivially copyable) |

The commands and events of the blocks are appended to the system's own, in block order, after the commands and events the system recorded before the loop and before those it records after it: the flush sees the order a serial loop would give.

### `BlockOutputs`

`count()` is the number of values; `each(callback)` calls `callback(const Output&)` for every value, the blocks in block order and each block in the order of its `output` calls. It stays valid until the system's next `eachParallel` or `eachBlockParallel`.

### The callback's contract

A callback runs on several threads at once, and the engine cannot see what it touches: a write outside the block is a data race. It writes only the rows of its block, through the references or spans it receives, or through a `Lookup<T>` on an entity of its block; it reads what its system declared. Everything else goes through `block`. It cannot start another `eachParallel` or `eachBlockParallel` of its own system (`OLY_ASSERT`). An exception from a callback stops the other blocks, reaches the caller of `frame` and leaves the `World` consistent. Every component and event type a callback names is registered before the first `frame` call ([Limits](../limits.md#the-callback-of-a-parallel-query)).

## Exactly one: `single` and `trySingle`

Many games have one player, one camera or one boss. `single` reads it without a loop.

| Method | 0 rows | 1 row | 2+ rows |
|---|---|---|---|
| `single()` | contract violation | the row | contract violation |
| `trySingle()` | `std::nullopt` | the row | contract violation |

### `Query::single`

```cpp
std::tuple<Entity, Ts&...> single();
```

Returns the only row as a tuple of the `Entity` and **references**, valid until the next structural change. Stops with `OLY_ASSERT` (`single: <Query type> with <n> rows; expected 1`) unless the query has exactly one row. Copy the value when you only need it for reading.

```cpp
void steerPlayer(oly::app::Query<Velocity, oly::ecs::With<Player>> players, oly::app::Res<const oly::input::ActionMap> actionMap) {
  auto [player, velocity] = players.single();
  const oly::input::Vector2 direction = actionMap->axis2d(game::move);

  velocity = Velocity{direction.x * 220.0f, direction.y * 220.0f};
}
```

```cpp
const Position target = std::get<1>(players.single());   // players: Query<const Position, With<Player>>
```

### `Query::trySingle`

```cpp
std::optional<std::tuple<Entity, Ts&...>> trySingle();
```

Like `single`, but returns `std::nullopt` when the query has no row. Stops with `OLY_ASSERT` (`trySingle: <Query type> with <n> rows; expected 0 or 1`) when it has more than one. Use it where the entity may not exist yet, for example in a HUD drawn while in the menu.

```cpp
void drawHealth(oly::app::Query<const Health, oly::ecs::With<Player>> players) {
  auto player = players.trySingle();

  if (!player) {
    return;
  }

  const int32_t value = std::get<1>(*player).value;
}
```
