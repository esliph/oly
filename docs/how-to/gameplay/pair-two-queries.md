# Pair two queries

[Docs](../../README.md#how-to-guides)

Combine the entities of two queries in one system: every enemy against the one player, or every bullet against every enemy. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`. It also assumes `PLUGINS math physics2d` in `cmake/game.cmake`: [math](../../reference/plugins/math.md) gives the vector operations, and [physics2d](../../reference/plugins/physics2d.md) moves `Position` by `Body`.

## Schema

Add to `<game>.oly`:

```
tag Enemy
tag Bullet
component Chaser { speed: f32 }
component Collider { radius: f32 }
```

## One against many

Read the small side into a local value first, then iterate the large side. Here the enemies chase the player:

```cpp
#include <tuple>

#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/math/vector.hpp"
#include "systems.hpp"

void chasePlayer(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<const oly::essentials2d::Position, const game::Chaser, oly::physics2d::Body, oly::ecs::With<game::Enemy>> enemies) {
  auto player = players.trySingle();

  if (!player) {
    return;
  }

  const oly::essentials2d::Position target = std::get<1>(*player);

  enemies.each([target](const oly::essentials2d::Position& position, const game::Chaser& chaser, oly::physics2d::Body& body) {
    const oly::math::Vector2 toTarget = oly::math::vectorOf(target) - oly::math::vectorOf(position);
    const oly::math::Vector2 velocity = oly::math::normalizeOr(toTarget, {0.0f, 0.0f}) * chaser.speed;

    body = oly::physics2d::Body{velocity.x, velocity.y};
  });
}

OLY_SYSTEM(chasePlayer);
```

## Each against each

Nest the loops. Changes go through `Commands`, so they are safe inside both.

```cpp
namespace {
  bool touches(const oly::essentials2d::Position& first, float firstRadius, const oly::essentials2d::Position& second, float secondRadius) {
    const float radii = firstRadius + secondRadius;

    return oly::math::distanceSquared(oly::math::vectorOf(first), oly::math::vectorOf(second)) <= radii * radii;
  }
}

void destroyTouching(oly::app::Query<const oly::essentials2d::Position, const game::Collider, oly::ecs::With<game::Bullet>> bullets, oly::app::Query<const oly::essentials2d::Position, const game::Collider, oly::ecs::With<game::Enemy>> enemies, oly::app::Commands commands) {
  bullets.each([&](oly::ecs::Entity bullet, const oly::essentials2d::Position& bulletPosition, const game::Collider& bulletCollider) {
    bool spent = false;

    enemies.each([&](oly::ecs::Entity enemy, const oly::essentials2d::Position& enemyPosition, const game::Collider& enemyCollider) {
      if (spent || !touches(bulletPosition, bulletCollider.radius, enemyPosition, enemyCollider.radius)) {
        return;
      }

      spent = true;
      commands.destroy(bullet);
      commands.destroy(enemy);
    });
  });
}

OLY_SYSTEM(destroyTouching);
```

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&chasePlayer>(oly::app::Update{}, "chasePlayer").after<&movePlayer>();
engine.addSystem<&destroyTouching>(oly::app::UpdateAfter{}, "destroyTouching");
```

The nested loop costs bullets × enemies checks: fine for hundreds of entities. For thousands, keep a spatial grid in a resource and look up only the neighbouring cells.

## In TypeScript

Read the player once with `single` or `trySingle`, which return a copy, then iterate the enemies by block:

```ts
const player = context.query({ read: [Position], with: [Player] }).trySingle();

if (player !== null) {
  const target = player.get(Position);

  context.query({ read: [Position, Chaser], write: [Body], with: [Enemy] }).eachBlock((block) => {
    const position = block.read(Position);
    const chaser = block.read(Chaser);
    const body = block.write(Body);

    for (let row = 0; row < block.count; ++row) {
      const deltaX = target.x - position.x.get(row);
      const deltaY = target.y - position.y.get(row);
      const length = Math.hypot(deltaX, deltaY) || 1;
      body.velocityX.set(row, (deltaX / length) * chaser.speed.get(row));
      body.velocityY.set(row, (deltaY / length) * chaser.speed.get(row));
    }
  });
}
```

For each against each, prefer a C++ system: the inner loop runs once per pair, and each field read in TypeScript is a call ([Keep the hot path fast](../keep-the-hot-path-fast.md)).

## See also

- [Queries in C++](../../reference/cpp/queries.md): `single`, `trySingle` and `each`.
- [Changes and validity](../../reference/contract/changes.md): the rules while a query iterates.
- [Apply damage and handle death](health-damage-and-death.md): the same nested loop, with damage and an event.
