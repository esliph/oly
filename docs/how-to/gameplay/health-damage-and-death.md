# Apply damage and handle death

[Docs](../../README.md#how-to-guides)

Take health from an enemy where a bullet hits it, and react to its death in several independent places: drop a coin, count the kill, destroy the enemy. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`. Bullets come from [Fire projectiles with a lifetime](projectile-with-a-lifetime.md).

## Schema

Add to `<game>.oly`:

```
tag Bullet
tag Enemy
tag Coin
component Collider { radius: f32 }
component Health { value: i32 }
component Score { kills: i32 }
event EnemyDied { entity: entity, x: f32, y: f32 }
```

## Code

The system applies the damage where it detects the hit, and emits `EnemyDied` once, when health crosses zero. The handlers react to the whole batch of the step.

```cpp
#include <cstdint>
#include <tuple>

#include "oly/app/handler.hpp"
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "systems.hpp"

namespace {
  bool touches(const oly::essentials2d::Position& first, float firstRadius, const oly::essentials2d::Position& second, float secondRadius) {
    const float deltaX = first.x - second.x;
    const float deltaY = first.y - second.y;
    const float radii = firstRadius + secondRadius;

    return deltaX * deltaX + deltaY * deltaY <= radii * radii;
  }
}

void hitEnemies(oly::app::Query<const oly::essentials2d::Position, const game::Collider, oly::ecs::With<game::Bullet>> bullets, oly::app::Query<const oly::essentials2d::Position, const game::Collider, game::Health, oly::ecs::With<game::Enemy>> enemies, oly::app::Commands commands, oly::app::Events<game::EnemyDied> enemyDied) {
  bullets.each([&](oly::ecs::Entity bullet, const oly::essentials2d::Position& bulletPosition, const game::Collider& bulletCollider) {
    bool hit = false;

    enemies.each([&](oly::ecs::Entity enemy, const oly::essentials2d::Position& enemyPosition, const game::Collider& enemyCollider, game::Health& health) {
      if (hit || health.value <= 0 || !touches(bulletPosition, bulletCollider.radius, enemyPosition, enemyCollider.radius)) {
        return;
      }

      hit = true;
      health.value -= 1;
      commands.destroy(bullet);

      if (health.value <= 0) {
        enemyDied.emit(game::EnemyDied{enemy, enemyPosition.x, enemyPosition.y});
      }
    });
  });
}

OLY_SYSTEM(hitEnemies);

OLY_HANDLER(dropCoin, game::EnemyDied) {
  for (const game::EnemyDied& died : events) {
    context.spawn(game::Coin{}, oly::essentials2d::Position{died.x, died.y});
  }
}

OLY_HANDLER(countKill, game::EnemyDied) {
  std::get<1>(context.query<game::Score>().single()).kills += static_cast<int32_t>(events.size());
}

OLY_HANDLER(destroyDead, game::EnemyDied) {
  for (const game::EnemyDied& died : events) {
    if (context.isAlive(died.entity)) {
      context.destroy(died.entity);
    }
  }
}
```

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&hitEnemies>(oly::app::UpdateAfter{}, "hitEnemies");
engine.on<game::EnemyDied>("dropCoin", [](oly::app::HandlerContext& context) { dropCoin(context, context.events<game::EnemyDied>()); });
engine.on<game::EnemyDied>("countKill", [](oly::app::HandlerContext& context) { countKill(context, context.events<game::EnemyDied>()); });
engine.on<game::EnemyDied>("destroyDead", [](oly::app::HandlerContext& context) { destroyDead(context, context.events<game::EnemyDied>()); });

engine.world().spawn(game::Score{0});
```

`hitEnemies` runs in `UpdateAfter`, after the movement of the step. `destroyDead` is registered last, so the handlers before it still find the enemy alive.

A reaction that belongs to one system only, with no other listener, can stay in that system as a deferred change through `Commands`.

## In TypeScript

A handler reads the batch as columns:

```ts
engine.on(EnemyDied, "destroyDead", (context, batch) => {
  const enemies = batch.read().entity;

  for (let index = 0; index < batch.count; ++index) {
    const enemy = enemies.get(index);

    if (context.isAlive(enemy)) {
      context.destroy(enemy);
    }
  }
});
```

`engine.addNativeHandler(EnemyDied, "dropCoin")` registers a C++ handler by its `OLY_HANDLER` name. A TypeScript handler and a C++ one of the same event run in registration order.

## See also

- [Events](../../reference/contract/events.md): batches, rounds and handler order.
- [Events in C++](../../reference/cpp/events.md): `Events<E>`, `OLY_HANDLER` and `Engine::on`.
- [Events](../../explanation/events.md): why events come in batches.
- [Pair two queries](pair-two-queries.md): the nested loop.
