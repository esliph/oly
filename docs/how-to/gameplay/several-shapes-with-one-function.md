# Draw several kinds of entity with one function

[Docs](../../README.md#how-to-guides)

Draw enemies, the player and any other kind with one function that copies the shapes and one that draws them, each picked by its own filters. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the code goes in `desktop/main.cpp`, next to the template's `draw`.

## Schema

Add to `<game>.oly`:

```
tag Enemy
tag Invulnerable
component Collider { radius: f32 }
```

## Code

The filters are part of the query's type, so a function template takes them as a parameter pack. Each query stays a parameter of the system, resolved once.

A render system cannot read the World, so the query function runs in `Extract` and copies each shape into a snapshot, which the render system draws.

```cpp
struct Shape {
  oly::essentials2d::Position position;
  float radius;
};

struct ShapeSnapshot {
  std::vector<Shape> enemies;
  std::vector<Shape> players;
};

template <class... Filters>
void copyShapes(oly::app::Query<const oly::essentials2d::Position, const game::Collider, Filters...> shapes, std::vector<Shape>& copies) {
  copies.clear();

  shapes.each([&](const oly::essentials2d::Position& position, const game::Collider& collider) { copies.push_back(Shape{position, collider.radius}); });
}

void extractShapes(oly::app::Query<const oly::essentials2d::Position, const game::Collider, oly::ecs::With<game::Enemy>> enemies, oly::app::Query<const oly::essentials2d::Position, const game::Collider, oly::ecs::With<game::Player>, oly::ecs::Without<game::Invulnerable>> players, oly::app::ExtractInto<ShapeSnapshot> snapshot) {
  copyShapes(enemies, snapshot->enemies);
  copyShapes(players, snapshot->players);
}

void drawSquares(const std::vector<Shape>& shapes, SDL_Renderer* renderer) {
  for (const Shape& shape : shapes) {
    const SDL_FRect box{shape.position.x - shape.radius, shape.position.y - shape.radius, shape.radius * 2, shape.radius * 2};
    SDL_RenderFillRect(renderer, &box);
  }
}

void drawShapes(oly::app::Extracted<ShapeSnapshot> snapshot, oly::app::FrameRes<oly::sdl_renderer::Device> device) {
  SDL_Renderer* renderer = device->renderer();

  SDL_SetRenderDrawColor(renderer, 255, 64, 64, 255);
  drawSquares(snapshot->enemies, renderer);

  SDL_SetRenderDrawColor(renderer, 64, 128, 255, 255);
  drawSquares(snapshot->players, renderer);
}
```

**Where you own the `Engine`** (native):

```cpp
engine.addSnapshot<ShapeSnapshot>();
engine.addSystem<&extractShapes>(oly::app::Extract{}, "extractShapes");
engine.addSystem<&drawShapes>(oly::app::Render{}, "drawShapes").after("draw");
```

`.after("draw")` draws over the template's squares, and the device [requires an order](../../reference/plugins/sdl-renderer.md#device).

An invulnerable player is left out of `players`, so it is not drawn while it has the tag.

## In TypeScript

The filters are values, so a plain function takes them:

```ts
type Filter = Pick<QuerySpec, "with" | "without">;

function drawSquares(context: SystemContext, filter: Filter, color: string): void {
  context.query({ read: [Position, Collider], ...filter }).eachBlock((block) => {
    const position = block.read(Position);
    const collider = block.read(Collider);

    for (let row = 0; row < block.count; ++row) {
      drawer.square(position.x.get(row), position.y.get(row), collider.radius.get(row) * 2, color);
    }
  });
}

drawSquares(context, { with: [Enemy] }, "red");
drawSquares(context, { with: [Player], without: [Invulnerable] }, "blue");
```

The template's `Drawer.square` has no color: add a `color` parameter to the interface and to the canvas drawer in `game.ts`.

## See also

- [Queries in C++](../../reference/cpp/queries.md): `With` and `Without`.
- [Engine and systems in C++](../../reference/cpp/engine-and-systems.md): `Query` as a system parameter.
