# Count entities

[Docs](../../README.md#how-to-guides)

Count the entities a query matches, for example to show how many enemies are alive. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the code goes in `desktop/main.cpp`, next to the template's `draw`.

## Schema

Add to `<game>.oly`:

```
tag Enemy
component Health { value: i32 }
```

## Code

A render system cannot read the World, so an `Extract` system counts and the render system writes the number. Add the rows of each table instead of visiting each entity: `eachBlock` calls back once per table, with one span per component.

```cpp
size_t countEnemies(oly::app::Query<const game::Health, oly::ecs::With<game::Enemy>>& enemies) {
  size_t total = 0;

  enemies.eachBlock([&total](std::span<const game::Health> healths) {
    total += healths.size();
  });

  return total;
}

struct EnemyCountSnapshot {
  size_t total = 0;
};

void extractEnemyCount(oly::app::Query<const game::Health, oly::ecs::With<game::Enemy>> enemies, oly::app::ExtractInto<EnemyCountSnapshot> snapshot) {
  snapshot->total = countEnemies(enemies);
}

void drawEnemyCount(oly::app::Extracted<EnemyCountSnapshot> snapshot, oly::app::FrameRes<oly::sdl_renderer::Device> device) {
  char text[32];

  std::snprintf(text, sizeof(text), "enemies %zu", snapshot->total);
  SDL_SetRenderDrawColor(device->renderer(), 255, 255, 255, 255);
  SDL_RenderDebugText(device->renderer(), 8.0f, 8.0f, text);
}
```

It needs `<cstddef>`, `<cstdio>` and `<span>`.

**Where you own the `Engine`** (native):

```cpp
engine.addSnapshot<EnemyCountSnapshot>();
engine.addSystem<&extractEnemyCount>(oly::app::Extract{}, "extractEnemyCount");
engine.addSystem<&drawEnemyCount>(oly::app::Render{}, "drawEnemyCount").after("draw");
```

`.after("draw")` draws over the template's squares, and the device [requires an order](../../reference/plugins/sdl-renderer.md#device).

The query needs at least one component to receive spans: a query of filters only has nothing to count.

## In TypeScript

A block carries its row count, so the query needs no component:

```ts
function count(world: World, spec: QuerySpec): number {
  let total = 0;

  world.query(spec).eachBlock((block) => {
    total += block.count;
  });

  return total;
}

count(engine.world, { with: [Enemy] });
```

## See also

- [Queries in C++](../../reference/cpp/queries.md): `each` and `eachBlock`.
- [ECS model](../../explanation/ecs-model.md): tables and why a block is cheap.
