# Apply a temporary status effect

[Docs](../../README.md#how-to-guides)

Stun an enemy for a few seconds: while stunned it stops and no system moves it, and the effect ends by itself. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`. It also assumes `PLUGINS math physics2d` in `cmake/game.cmake`: [math](../../reference/plugins/math.md) gives the vector operations, and [physics2d](../../reference/plugins/physics2d.md) moves `Position` by `Body`.

## Schema

Add to `<game>.oly`:

```
tag Enemy
tag Stunned
component Chaser { speed: f32 }
event Shocked { target: entity }
```

## Code

A tag marks the effect, and a task with the enemy in its payload removes it. The chase system leaves out stunned enemies with `Without`, so it pays nothing for them.

```cpp
#include <tuple>

#include "oly/app/handler.hpp"
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/app/task_context.hpp"
#include "oly/math/vector.hpp"
#include "systems.hpp"

namespace {
  // An initial value, not measured.
  constexpr double StunSeconds = 2.0;

  struct StunTarget {
    oly::ecs::Entity enemy;
  };

  void endStun(oly::app::TaskContext& context) {
    const oly::ecs::Entity enemy = context.payload<StunTarget>().enemy;

    if (context.isAlive(enemy)) {
      context.remove<game::Stunned>(enemy);
    }
  }

  void stun(oly::app::DirectContext& context, oly::ecs::Entity enemy, double seconds) {
    if (!context.isAlive(enemy) || context.has<game::Stunned>(enemy)) {
      return;
    }

    oly::physics2d::Body* body = context.tryGet<oly::physics2d::Body>(enemy);

    if (body != nullptr) {
      *body = oly::physics2d::Body{0.0f, 0.0f};
    }

    context.add(enemy, game::Stunned{});
    context.schedule().after(seconds, endStun, StunTarget{enemy});
  }
}

OLY_HANDLER(applyShock, game::Shocked) {
  for (const game::Shocked& shocked : events) {
    stun(context, shocked.target, StunSeconds);
  }
}

void chasePlayer(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<const oly::essentials2d::Position, const game::Chaser, oly::physics2d::Body, oly::ecs::With<game::Enemy>, oly::ecs::Without<game::Stunned>> enemies) {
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

`stun` takes a `DirectContext`, so a handler, a task or a state hook can call it with its own context.

**Where you own the `Engine`** (native):

```cpp
engine.on<game::Shocked>("applyShock", [](oly::app::HandlerContext& context) { applyShock(context, context.events<game::Shocked>()); });
engine.addSystem<&chasePlayer>(oly::app::Update{}, "chasePlayer").after<&movePlayer>();
```

An effect on many entities at once that changes every few steps is cheaper as a `u8` field than as a tag: [Give an ability a cooldown](ability-with-a-cooldown.md).

## In TypeScript

The task is a closure over the enemy, and the filter is `without` in the query spec:

```ts
function stun(context: HandlerContext, enemy: Entity, seconds: number): void {
  if (!context.isAlive(enemy) || context.has(enemy, Stunned)) {
    return;
  }

  context.add(enemy, Stunned);
  context.schedule.after(seconds, (task) => {
    if (task.isAlive(enemy)) {
      task.remove(enemy, Stunned);
    }
  });
}

const chasers = context.query({ read: [Position, Chaser], write: [Body], with: [Enemy], without: [Stunned] });
```

## See also

- [Changes and validity](../../reference/contract/changes.md): direct changes in a handler or task.
- [Schedule](../../reference/contract/schedule.md): payloads and when a task runs.
- [Queries in C++](../../reference/cpp/queries.md): `With` and `Without`.
- [ECS model](../../explanation/ecs-model.md): why a filter costs nothing per entity.
