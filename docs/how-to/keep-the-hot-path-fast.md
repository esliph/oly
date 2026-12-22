# Keep the hot path fast

[Docs](../README.md#how-to-guides)

Make a system that runs over many entities every step cheap, and measure the result. It assumes a game with systems and queries ([Engine and systems in C++](../reference/cpp/engine-and-systems.md)); the costs behind each step are in [Cost model](../explanation/cost-model.md).

## 1. Split components by who reads them

A query loads only the columns of its components. Put data that one system reads together in one component, and data that different systems read in different components: a movement system that reads `Position` should not drag `Health` along.

## 2. Keep flags out of the archetype

A tag that comes and goes every few steps moves the entity between tables each time. A flag that changes often is a `u8` field: [Give an ability a cooldown](gameplay/ability-with-a-cooldown.md).

## 3. Take queries as system parameters

A `Query` parameter is resolved once, when the registration closes: a step does no lookup. In a handler, a task or a hook, `context.query<...>()` looks the query up in a cache on each call: take the reference once, outside any loop.

Iterate with `each` or `eachBlock`, and keep `get` and `Lookup` for a few entities: the player, the boss, a target.

## 4. Iterate by block in the tightest loops

`eachBlock` gives whole columns as spans, which the compiler can vectorize. With `component Drift { x: f32, y: f32 }` in `<game>.oly`:

```cpp
void drift(oly::app::Query<oly::essentials2d::Position, const game::Drift> drifting, const oly::app::StepInfo& step) {
  const float deltaTime = step.fixedDeltaTime;

  drifting.eachBlock([deltaTime](std::span<oly::essentials2d::Position> positions, std::span<const game::Drift> drifts) {
    for (size_t row = 0; row < positions.size(); ++row) {
      positions[row].x += drifts[row].x * deltaTime;
      positions[row].y += drifts[row].y * deltaTime;
    }
  });
}

OLY_SYSTEM(drift);
```

## 5. Spread the largest loops over threads

A system whose rows are independent can run its query on every thread with `eachParallel`: [Run systems in parallel](run-systems-in-parallel.md).

## 6. Keep render cheap

The `Render` phase runs once per display frame, which may be more often than the fixed step. A render system reads no query: an `Extract` system fills a snapshot from queries, and the `Render` system draws the snapshot ([Snapshots](../reference/cpp/engine-and-systems.md#snapshots)). Allocate nothing per entity in either.

## 7. Measure a release build

Asserts are off in a release build, and the numbers are the ones a player gets:

```sh
./oly run --release
```

Profile that executable with any native profiler. Compare against a baseline measured in the same session: the environment is noisy, and only ratios of the same run compare. Turn on `engine.setTimingEnabled(true)` to read the time of each system and flush from `engine.systemTimings()` and `engine.flushTimings()`.

## In TypeScript

On the web, each call between TypeScript and the WASM has a fixed cost. Pay it per system, per table or per event batch, never per entity.

- **Iterate with `eachBlock`.** `get`, `set`, `single` and `trySingle` are for one entity.

  ```ts
  world.query({ write: [Position], with: [Enemy] }).eachBlock((block) => {
    const position = block.write(Position);

    for (let row = 0; row < block.count; ++row) {
      position.x.set(row, position.x.get(row) + 1);
    }
  });
  ```

- **Use `raw()` in the hottest loops.** It gives the typed array, its base and its stride: one array access per element. Take it inside the block, and call nothing that can allocate in the WASM (`spawn`, `add`, `emit`) while you use it.

  ```ts
  const x = block.write(Position).x.raw();

  for (let row = 0; row < block.count; ++row) {
    x.array[x.base + row * x.stride] += 1;
  }
  ```

- **Move per-entity work to C++** once the count grows, and register it by name: `engine.addNativeSystem(Phase.Update, "drift")`.
- **Handle events in batches.** A handler gets the whole batch of a round in one call.
- **Measure in the browser** with its profiler, on the running game.

## See also

- [Cost model](../explanation/cost-model.md): what each change and each crossing costs.
- [Web boundary](../explanation/web-boundary.md): why the crossing has a cost.
- [Queries in C++](../reference/cpp/queries.md) and [Queries in TypeScript](../reference/typescript/queries.md).
- [Benchmark results](../reference/benchmarks/README.md): the measured numbers.
