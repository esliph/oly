# Draw several kinds of entity with one function

[Docs](../../README.md#how-to-guides)

Write one drawing function and call it for enemies, the player and any other kind, each picked by its own filters. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the code goes in `desktop/main.cpp`, next to the template's `draw`.

## Schema

Add to `<game>.oly`:

```
tag Enemy
tag Invulnerable
component Collider { radius: f32 }
```

## Code

The filters are part of the query's type, so a function template takes them as a parameter pack. Each query stays a parameter of the system, resolved once.

```cpp
template <class... Filters>
void drawSquares(oly::app::Query<const oly::essentials2d::Position, const game::Collider, Filters...> shapes, SDL_Renderer* renderer) {
  shapes.each([renderer](const oly::essentials2d::Position& position, const game::Collider& collider) {
    const SDL_FRect box{position.x - collider.radius, position.y - collider.radius, collider.radius * 2, collider.radius * 2};
    SDL_RenderFillRect(renderer, &box);
  });
}

void drawShapes(oly::app::Query<const oly::essentials2d::Position, const game::Collider, oly::ecs::With<game::Enemy>> enemies, oly::app::Query<const oly::essentials2d::Position, const game::Collider, oly::ecs::With<game::Player>, oly::ecs::Without<game::Invulnerable>> players, oly::app::FrameRes<oly::sdl_renderer::Device> device) {
  SDL_Renderer* renderer = device->renderer();

  SDL_SetRenderDrawColor(renderer, 255, 64, 64, 255);
  drawSquares(enemies, renderer);

  SDL_SetRenderDrawColor(renderer, 64, 128, 255, 255);
  drawSquares(players, renderer);
}
```

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&drawShapes>(oly::app::Render{}, "drawShapes");
```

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
