# Queries in C++

[Reference](../../README.md#reference) · Contract: [Changes and validity](../contract/changes.md) · TypeScript: [Queries in TypeScript](../typescript/queries.md)

Headers: `oly/ecs/query.hpp` for `ecs::Query`, `With`, `Without` and `Changed`, `oly/ecs/tick.hpp` for `Tick` and `ChangeTicks`, `oly/ecs/world.hpp` for `World::query`, `oly/app/system_parameters.hpp` for the `Query` a system declares, and `oly/app/parallel.hpp` for the parallel loops. What a callback may change while a query iterates: [Rules while a query iterates](../contract/changes.md#rules-while-a-query-iterates). The rules of a parallel query: [Parallel systems](../contract/parallel.md).

## The query spec

### `World::query`

```cpp
template <class... Ts, class... Filters>
Query<Ts...>& query(Filters... filters);
```

Returns the query of the components `Ts` and the filters, created on the first call and the same object on every later call with the same `Ts` and filters. The `World` keeps its list of matched tables up to date as archetypes appear, so a repeated call is cheap. The `Query` is valid while its `World` exists. `const T` reads a component and `T` reads and writes it. A tag in `Ts` does not compile (`tag in Query<Ts...> is not allowed; use With<Tag>/Without<Tag> (R-QY-2)`), and neither does a reference or a `volatile` type (`Query<Ts...> accepts only T or const T`).

`EngineContext::query` has the same signature and forwards to the `World`, for a handler, a task or a hook. A system declares an [`oly::app::Query`](engine-and-systems.md#query) parameter instead, with the filters in the same list:

```cpp
void integrate(oly::app::Query<oly::essentials2d::Position, const game::Velocity, oly::ecs::With<game::Enemy>, oly::ecs::Without<game::Frozen>> bodies, const oly::app::StepInfo& step) {
  const float deltaTime = step.fixedDeltaTime;

  bodies.each([deltaTime](oly::essentials2d::Position& position, const game::Velocity& velocity) {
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

**On the web**, the client registers it by name: [TypeScript](../typescript/engine-and-systems.md).

### `With` and `Without`

```cpp
template <class... Us>
struct With {};
template <class... Us>
struct Without {};
```

Filters: `With<Us...>` keeps the entities that have every `U`, and `Without<Us...>` the entities that have none. They give no data, so they accept tags.

| In the query | Gives | Accepts tags |
|---|---|---|
| `const T` | a read-only reference | no |
| `T` | a read-write reference | no |
| `With<Us...>` | filtering only | yes |
| `Without<Us...>` | filtering only | yes |
| `Changed<T>` | filtering only | no |

### `Changed`

```cpp
template <class T>
struct Changed {};
```

A filter that keeps the rows whose `T` changed after the `lastRun` of the iteration's [`ChangeTicks`](#changeticks). It matches as `With<T>`, so the query does not have to name `T` in its components. `T` is a data component, and a query takes at most one `Changed`. A table whose largest `T` tick is not after `lastRun` is skipped without visiting its rows. What marks a component: [Change ticks](../contract/changes.md#change-ticks).

`Changed<T>` filters rows, not spans: `each`, `eachIn` and `eachParallel` honor it. `eachBlock`, `eachBlockIn`, `single` and `trySingle` on a query with a `Changed` stop with `OLY_ASSERT` (`<operation>: <Query type> has a Changed filter, which only each and eachIn honor`); on a system's `Query`, `eachBlock`, `eachBlockParallel`, `single` and `trySingle` do not compile.

```cpp
const oly::ecs::ChangeTicks ticks{world.changeTick(), lastRun};

world.query<const oly::essentials2d::Position>(oly::ecs::Changed<oly::essentials2d::Position>{}).each(ticks, [&](oly::ecs::Entity entity, const oly::essentials2d::Position& position) {
  spatialIndex.update(entity, position);
});
```

### `ChangeTicks`

```cpp
using Tick = uint64_t;

struct ChangeTicks {
  Tick current;
  Tick lastRun;
};
```

Every iteration method has an overload that takes `const ChangeTicks& ticks` first: `each`, `eachBlock`, `single`, `trySingle`, `eachIn`, `eachBlockIn`, and `collectBlocks(blockRows, ticks, blocks)`. `ticks.current` is the tick the visited rows are marked with, and `ticks.lastRun` is the tick `Changed<T>` compares with. The form without ticks marks with `World::changeTick()` and uses a `lastRun` of 0, so a `Changed<T>` keeps every row. A `ticks.current` above `World::changeTick()` stops with `OLY_ASSERT` (`<operation>: <Query type> ticks.current=<tick> above the change tick=<tick>`). A system's `Query` passes the ticks of its system ([The ticks of a system](../contract/changes.md#the-ticks-of-a-system)).

## Iterate

The entities with the same components live in one table, one per archetype. While a loop runs, the `World` counts as iterating.

### `Query::each`

```cpp
template <class F>
void each(F&& callback);
```

Calls `callback(Ts&...)` or `callback(Entity, Ts&...)` once per entity: add `oly::ecs::Entity` first to get the handle. The references point into the tables and are valid only inside the call.

```cpp
healths.each([&](oly::ecs::Entity entity, const game::Health& health) {
  if (health.value <= 0) {
    commands.destroy(entity);
  }
});
```

### `Query::eachBlock`

```cpp
template <class F>
void eachBlock(F&& callback);
```

Calls `callback(std::span<Ts>...)` once per matched table with rows, one span per component, `std::span<const T>` for `const T`. The spans are the stored columns, with no copy, for whole-column loops the compiler can vectorize.

```cpp
bodies.eachBlock([](std::span<oly::essentials2d::Position> positions, std::span<const game::Velocity> velocities) {
  for (size_t row = 0; row < positions.size(); ++row) {
    positions[row].x += velocities[row].x;
  }
});
```

### `RowBlock` and `Query::collectBlocks`

```cpp
struct RowBlock {
  uint32_t table;
  uint32_t firstRow;
  uint32_t rowCount;
};

void collectBlocks(uint32_t blockRows, std::vector<RowBlock>& blocks);
template <class F>
void eachIn(const RowBlock& block, F&& callback);
template <class F>
void eachBlockIn(const RowBlock& block, F&& callback);
std::span<const Entity> entitiesOf(const RowBlock& block) const;
[[nodiscard]] detail::IterationGuard iterationGuard();
```

The pieces a parallel loop is built from; a game calls [`eachParallel`](#queryeachparallel). `collectBlocks` empties `blocks`, then cuts each matched table into blocks of at most `blockRows` rows, tables in matched order and rows in order; `table` is the position of the table among the matched ones. The matched order is ascending archetype id. A `World::collectArchetypes` that removes a table shifts the positions: call `collectBlocks` again after a collection. `collectBlocks` is not `const`: it skips the tables whose `Changed` column has a largest tick not newer than `lastRun`, and it raises the largest tick of the mutable columns of the tables it keeps, so the blocks that run in parallel write only row ticks. `eachIn` and `eachBlockIn` must get the same ticks as `collectBlocks`. `eachIn` and `eachBlockIn` run `each` and `eachBlock` on one block, and `entitiesOf` gives its entities. The caller holds `iterationGuard()` while it calls `eachIn` and `eachBlockIn`. Stops with `OLY_ASSERT` on `blockRows` 0 (`collectBlocks: blockRows=0`), without a guard (`eachIn: <Query type> without an iterationGuard()`) on a block that no longer fits its table (`eachIn: <Query type> block table=<t> rows=<first>+<count> is stale or out of range`) and on `ticks.current` above the largest tick of a mutable column of the block's table (`eachIn: <Query type> ticks.current=<n> above the largest tick=<m> of a mutable column`), with `eachBlockIn` in place of `eachIn` for that call.

## Iterate in parallel

The two loops exist on the `Query` parameter of a system, and on no other query. They cut the rows into blocks of at most `ParallelBlockRows` rows and run the blocks on the `Engine`'s threads; the result is the same on any thread count ([Parallel queries](../contract/parallel.md#parallel-queries)). The callback runs on several threads at once and must follow [The callback of a parallel query](../contract/parallel.md#the-callback-of-a-parallel-query).

```cpp
void removeDead(oly::app::Query<const game::Health, oly::ecs::With<game::Enemy>> enemies, oly::app::Res<game::Score> score) {
  const oly::app::BlockOutputs<oly::ecs::Entity> dead = enemies.eachParallel<oly::ecs::Entity>([](oly::app::BlockContext<oly::ecs::Entity>& block, oly::ecs::Entity entity, const game::Health& health) {
    if (health.value <= 0) {
      block.commands().destroy(entity);
      block.output(entity);
    }
  });

  score->kills += static_cast<int32_t>(dead.count());
}

OLY_SYSTEM(removeDead);
```

### `Query::eachParallel`

```cpp
template <class Output = NoOutput, class F>
BlockOutputs<Output> eachParallel(F&& callback);
```

Calls `callback(BlockContext<Output>&, Ts&...)` or `callback(BlockContext<Output>&, Entity, Ts&...)` once per row, and returns what the blocks passed to `output`. `Output` must be trivially copyable (`eachParallel: the Output must be trivially copyable`). Stops with `OLY_ASSERT` on a query that is not a system parameter (`eachParallel: the Query does not come from a system parameter`) and inside a block of the same system (`eachParallel: nested inside a parallel loop of the same system; a block cannot start a parallel loop`).

### `Query::eachBlockParallel`

```cpp
template <class Output = NoOutput, class F>
BlockOutputs<Output> eachBlockParallel(F&& callback);
```

Calls `callback(BlockContext<Output>&, std::span<Ts>...)` once per block, one span per component. Same errors as `eachParallel`, named `eachBlockParallel` for the system parameter check.

### `ParallelBlockRows` and `NoOutput`

```cpp
inline constexpr uint32_t ParallelBlockRows = 1024;
struct NoOutput {};
```

`ParallelBlockRows` is the most rows of a block. `NoOutput`, the default `Output`, means the blocks output nothing: `BlockContext<NoOutput>` has no `output`.

### `BlockContext`

```cpp
template <class Output>
class BlockContext {
 public:
  std::span<const ecs::Entity> entities() const noexcept;
  uint32_t index() const noexcept;
  BlockCommands commands() noexcept;
  template <class E>
  void emit(const E& event);
  void output(const Output& value) requires(!std::is_same_v<Output, NoOutput>);
};
```

What one block sees, valid only during the callback. `entities()` are the entities of the block's rows, in row order. `index()` is the block's position in block order, from 0. `commands()` records deferred changes and `emit` events, both joined to the system's own in block order ([Parallel queries](../contract/parallel.md#parallel-queries)). `E` must be trivially copyable (`BlockContext::emit: the event must be trivially copyable`) and declared (`OLY_ASSERT`: `emit: event "<E>" not declared`). `output` records a value for the `BlockOutputs`.

### `BlockCommands`

```cpp
template <class T>
void add(ecs::Entity entity, T&& value);
template <class T>
void remove(ecs::Entity entity);
void destroy(ecs::Entity entity);
void addById(ecs::Entity entity, ecs::ComponentId componentId, void* value);
void removeById(ecs::Entity entity, ecs::ComponentId componentId);
```

The deferred changes of a block, on entities that exist, as [`CommandBuffer`](world-and-entities.md#commandbuffer). It has no `spawn`.

### `BlockOutputs`

```cpp
template <class Output>
class BlockOutputs {
 public:
  uint32_t count() const noexcept;
  template <class F>
  void each(F&& callback) const;
};
```

`count()` is the number of values. `each` calls `callback(const Output&)` for every value: the blocks in block order, each block's values in the order of its `output` calls. It runs on the thread of the system, after the loop. Valid until the system's next `eachParallel` or `eachBlockParallel`.

## Exactly one: `single` and `trySingle`

| Call | 0 rows | 1 row | 2 or more rows |
|---|---|---|---|
| `single()` | contract error | the row | contract error |
| `trySingle()` | `std::nullopt` | the row | contract error |

### `Query::single`

```cpp
std::tuple<Entity, Ts&...> single();
```

The only row, as its `Entity` and references, valid until the next structural change ([What stays valid](../contract/changes.md#what-stays-valid)). Stops with `OLY_ASSERT` (`single: <Query type> with <n> rows; expected 1`) unless the query has exactly one row.

```cpp
const oly::essentials2d::Position target = std::get<1>(players.single());
```

### `Query::trySingle`

```cpp
std::optional<std::tuple<Entity, Ts&...>> trySingle();
```

As `single`, with `std::nullopt` when the query has no row, for an entity that may not exist yet. Stops with `OLY_ASSERT` (`trySingle: <Query type> with <n> rows; expected 0 or 1`) when it has more than one.

```cpp
void showHealth(oly::app::Query<const game::Health, oly::ecs::With<game::Player>> players, oly::app::Res<game::Hud> hud) {
  const auto player = players.trySingle();

  if (!player) {
    return;
  }

  hud->health = std::get<1>(*player).value;
}

OLY_SYSTEM(showHealth);
```
