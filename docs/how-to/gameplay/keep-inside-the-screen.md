# Keep entities inside the screen

[Docs](../../README.md#how-to-guides)

Stop the player at the edges of the screen, or make other entities wrap around to the opposite edge. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`. It also assumes `PLUGINS math` in `cmake/game.cmake` ([math](../../reference/plugins/math.md)).

## Schema

Add to `<game>.oly`:

```
tag Asteroid
component Collider { radius: f32 }
```

## Code

Both systems run in `UpdateAfter`, after everything that moves entities in the step.

```cpp
#include <algorithm>

#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/math/curves.hpp"
#include "systems.hpp"

namespace {
  // The template's logical size.
  constexpr float WorldWidth = 640.0f;
  constexpr float WorldHeight = 360.0f;
}

void confinePlayer(oly::app::Query<oly::essentials2d::Position, const game::Collider, oly::ecs::With<game::Player>> players) {
  players.each([](oly::essentials2d::Position& position, const game::Collider& collider) {
    position.x = std::clamp(position.x, collider.radius, WorldWidth - collider.radius);
    position.y = std::clamp(position.y, collider.radius, WorldHeight - collider.radius);
  });
}

OLY_SYSTEM(confinePlayer);

void wrapAsteroids(oly::app::Query<oly::essentials2d::Position, oly::ecs::With<game::Asteroid>> asteroids) {
  asteroids.each([](oly::essentials2d::Position& position) {
    position.x = oly::math::wrap(position.x, 0.0f, WorldWidth);
    position.y = oly::math::wrap(position.y, 0.0f, WorldHeight);
  });
}

OLY_SYSTEM(wrapAsteroids);
```

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&confinePlayer>(oly::app::UpdateAfter{}, "confinePlayer");
engine.addSystem<&wrapAsteroids>(oly::app::UpdateAfter{}, "wrapAsteroids").after<&confinePlayer>();
```

The two systems both write `Position`, so they need a constraint between them even though their entities differ: without it the first frame stops on the conflict ([Parallel systems](../../reference/contract/parallel.md)).

## In TypeScript

The same loops, by block. `%` keeps the sign of its first argument, hence the second `%` for positions left of or above zero:

```ts
engine.addSystem(Phase.UpdateAfter, "wrapAsteroids", (context) => {
  context.query({ write: [Position], with: [Asteroid] }).eachBlock((block) => {
    const position = block.write(Position);

    for (let row = 0; row < block.count; ++row) {
      position.x.set(row, ((position.x.get(row) % WorldWidth) + WorldWidth) % WorldWidth);
      position.y.set(row, ((position.y.get(row) % WorldHeight) + WorldHeight) % WorldHeight);
    }
  });
});
```

## See also

- [Loop](../../reference/contract/loop.md): the order of the phases in a step.
- [Engine and systems in C++](../../reference/cpp/engine-and-systems.md): phases and constraints.
