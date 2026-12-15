# Attach one entity to another

[Docs](../../README.md#how-to-guides)

Make a shield, a health bar or a turret follow its owner at a fixed offset, and go away with it. It assumes a game made from the template ([The game template](../../reference/game-template.md)), which turns on `essentials2d` through `DIMENSION 2d`: the code goes in `desktop/main.cpp`.

## Schema

Add to `<game>.oly`:

```
tag Shield
```

`Parent`, `Position` and `WorldTransform` come from `essentials2d` ([essentials2d](../../reference/plugins/essentials2d.md)).

## Code

Give the child a `Parent` that names the owner. Its `Position` becomes an offset from the owner, and `essentials2d` writes its place in the world to `WorldTransform`.

**Where you own the `Engine`** (native), in `onStart`:

```cpp
const oly::ecs::Entity player = engine.world().spawn(game::Player{}, oly::essentials2d::Position{LogicalWidth / 2.0f, LogicalHeight / 2.0f});
engine.world().spawn(game::Shield{}, oly::essentials2d::Position{0.0f, -12.0f}, oly::essentials2d::Parent{player});

engine.addSystem<&drawShields>(oly::app::Render{}, "drawShields");
```

Draw the child from `WorldTransform`, not from `Position`. In `desktop/main.cpp`, next to the template's `draw`:

```cpp
constexpr float ShieldSize = 6.0f;

void drawShields(oly::app::Query<const oly::essentials2d::WorldTransform, oly::ecs::With<game::Shield>> shields, oly::app::FrameRes<oly::sdl_renderer::Device> device) {
  SDL_Renderer* renderer = device->renderer();

  SDL_SetRenderDrawColor(renderer, 64, 160, 255, 255);
  shields.each([renderer](const oly::essentials2d::WorldTransform& transform) {
    const SDL_FRect box{transform.x - ShieldSize / 2, transform.y - ShieldSize / 2, ShieldSize, ShieldSize};
    SDL_RenderFillRect(renderer, &box);
  });
}
```

Destroying the player destroys the shield. `remove<oly::essentials2d::Parent>` detaches it, and it keeps its local values. A system spawns a child the same way, through `Commands::spawn`.

To follow an owner without inheriting its rotation and scale, or to outlive it, keep the owner in an `entity` field and copy its `Position` in a system of `UpdateAfter`.

## In TypeScript

The values of `spawn` are keyed by qualified name:

```ts
const player = engine.world.spawn([Player, Position], { "essentials2d::Position": { x: 320, y: 180 } });
engine.world.spawn([Shield, Position, Parent], { "essentials2d::Position": { x: 0, y: -12 }, "essentials2d::Parent": { entity: player } });
```

The render system reads `WorldTransform` with `with: [Shield]`.

## See also

- [essentials2d](../../reference/plugins/essentials2d.md): `Parent`, `WorldTransform` and when it is written.
- [Transforms](../../explanation/transforms.md): local and derived values.
- [Make the camera follow the player](camera-that-follows.md): follow a target without a parent.
