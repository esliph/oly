# Find the nearest entity

[Docs](../../README.md#how-to-guides)

Find the enemy nearest to a point, for example to give a missile its target when it is fired. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`. It also assumes `PLUGINS math physics2d` in `cmake/game.cmake` ([math](../../reference/plugins/math.md), [physics2d](../../reference/plugins/physics2d.md)), and the steering of [Steer a homing projectile](homing-projectile.md).

## Schema

Add to `<game>.oly`:

```
tag Enemy
component Homing { target: entity, speed: f32 }
action fire: button
```

## Code

Compare squared distances: the order is the same as with distances, without a square root per entity.

```cpp
#include <limits>
#include <tuple>

#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/math/vector.hpp"
#include "systems.hpp"

namespace {
  // Pixels per second; an initial value, not measured.
  constexpr float MissileSpeed = 300.0f;

  oly::ecs::Entity nearestEnemy(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Enemy>>& enemies, const oly::math::Vector2& point) {
    oly::ecs::Entity nearest = oly::ecs::NullEntity;
    float nearestSquared = std::numeric_limits<float>::infinity();

    enemies.each([&](oly::ecs::Entity entity, const oly::essentials2d::Position& position) {
      const float squared = oly::math::distanceSquared(oly::math::vectorOf(position), point);

      if (squared < nearestSquared) {
        nearestSquared = squared;
        nearest = entity;
      }
    });

    return nearest;
  }
}

void fireMissile(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Res<const oly::input::ActionMap> actions, oly::app::Commands commands) {
  auto player = players.trySingle();

  if (!actions->button(game::fire).pressed || !player) {
    return;
  }

  const oly::essentials2d::Position origin = std::get<1>(*player);
  const oly::ecs::Entity target = nearestEnemy(enemies, oly::math::vectorOf(origin));

  if (target == oly::ecs::NullEntity) {
    return;
  }

  commands.spawn(origin, oly::physics2d::Body{0.0f, 0.0f}, game::Homing{target, MissileSpeed});
}

OLY_SYSTEM(fireMissile);
```

**Where you own the `Engine`** (native):

```cpp
engine.actions().bind(game::fire, oly::input::Key::F);
engine.addSystem<&fireMissile>(oly::app::UpdateBefore{}, "fireMissile");
```

`fireMissile` runs in `UpdateBefore`, so it reads the positions of the previous step and needs no constraint against `movePlayer`. For many queries of "nearest" per step, a spatial index kept in a resource beats a scan per query: [`ColliderIndex`](../../reference/plugins/physics2d.md#colliderindex) for shapes and rays, [`PointGrid`](../../reference/plugins/crowd2d.md) for many agents that look at each other ([Make a crowd separate](crowd-that-separates.md)).

## In TypeScript

The scan reads the positions by block:

```ts
function nearestEnemy(context: SystemContext, x: number, y: number): Entity | null {
  let nearest: Entity | null = null;
  let nearestDistance = Infinity;

  context.query({ read: [Position], with: [Enemy] }).eachBlock((block) => {
    const position = block.read(Position);

    for (let row = 0; row < block.count; ++row) {
      const deltaX = position.x.get(row) - x;
      const deltaY = position.y.get(row) - y;
      const distance = deltaX * deltaX + deltaY * deltaY;

      if (distance < nearestDistance) {
        nearestDistance = distance;
        nearest = block.entity(row);
      }
    }
  });

  return nearest;
}
```

## See also

- [Queries in C++](../../reference/cpp/queries.md): `each` with the `Entity`.
- [Steer a homing projectile](homing-projectile.md).
- [Keep the hot path fast](../keep-the-hot-path-fast.md).
