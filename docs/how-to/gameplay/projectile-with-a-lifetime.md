# Fire projectiles with a lifetime

[Docs](../../README.md#how-to-guides)

Fire a bullet toward the mouse while a button is held, at most once per interval, and destroy each bullet after a fixed time. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`. It also assumes `PLUGINS physics2d` in `cmake/game.cmake`, which moves `Position` by `Body` ([physics2d](../../reference/plugins/physics2d.md)).

## Schema

Add to `<game>.oly`:

```
tag Bullet
component Lifetime { seconds: f32 }
component Weapon { interval: f32, cooldown: f32 }
action shoot: button
action aim: pointer
```

## Code

```cpp
#include <cmath>

#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "systems.hpp"

namespace {
  // Pixels per second and seconds; initial values, not measured.
  constexpr float BulletSpeed = 600.0f;
  constexpr float BulletSeconds = 1.5f;
}

void expire(oly::app::Query<game::Lifetime> lifetimes, oly::app::Commands commands, const oly::app::StepInfo& step) {
  lifetimes.each([&](oly::ecs::Entity entity, game::Lifetime& lifetime) {
    lifetime.seconds -= step.fixedDeltaTime;

    if (lifetime.seconds <= 0.0f) {
      commands.destroy(entity);
    }
  });
}

OLY_SYSTEM(expire);

void fireWeapon(oly::app::Query<const oly::essentials2d::Position, game::Weapon, oly::ecs::With<game::Player>> players, oly::app::Res<const oly::input::ActionMap> actions, oly::app::Commands commands, const oly::app::StepInfo& step) {
  auto player = players.trySingle();

  if (!player) {
    return;
  }

  auto& [entity, position, weapon] = *player;
  weapon.cooldown = std::fmax(0.0f, weapon.cooldown - step.fixedDeltaTime);

  const oly::input::PointerState aim = actions->pointer(game::aim);

  if (!actions->button(game::shoot).held || weapon.cooldown > 0.0f || !aim.valid) {
    return;
  }

  const float deltaX = aim.x - position.x;
  const float deltaY = aim.y - position.y;
  const float length = std::sqrt(deltaX * deltaX + deltaY * deltaY);

  if (length == 0.0f) {
    return;
  }

  weapon.cooldown = weapon.interval;
  commands.spawn(game::Bullet{}, oly::essentials2d::Position{position.x, position.y}, oly::physics2d::Body{deltaX / length * BulletSpeed, deltaY / length * BulletSpeed}, game::Lifetime{BulletSeconds});
}

OLY_SYSTEM(fireWeapon);
```

**Where you own the `Engine`** (native):

```cpp
engine.actions().bind(game::shoot, oly::input::MouseButton::Left);
engine.addSystem<&expire>(oly::app::Update{}, "expire");
engine.addSystem<&fireWeapon>(oly::app::Update{}, "fireWeapon").after<&movePlayer>();

engine.world().spawn(game::Player{}, oly::essentials2d::Position{LogicalWidth / 2.0f, LogicalHeight / 2.0f}, game::Weapon{0.2f, 0.0f});
```

`fireWeapon` reads the `Position` that `movePlayer` writes in the same phase, so it needs the constraint `after`; without it the first frame stops on the conflict ([Loop](../../reference/contract/loop.md)).

For a few long-lived entities, one task with the entity in its payload is simpler than a component timer: [Give an ability a cooldown](ability-with-a-cooldown.md).

## In TypeScript

A TypeScript system reads and writes the timer by block, and its `destroy` is deferred like `Commands::destroy`:

```ts
engine.addSystem(Phase.Update, "expire", (context) => {
  const deltaTime = context.fixedDeltaTime;

  context.query({ write: [Lifetime] }).eachBlock((block) => {
    const lifetime = block.write(Lifetime);

    for (let row = 0; row < block.count; ++row) {
      const remaining = lifetime.seconds.get(row) - deltaTime;
      lifetime.seconds.set(row, remaining);

      if (remaining <= 0) {
        context.destroy(block.entity(row));
      }
    }
  });
});
```

## See also

- [Changes and validity](../../reference/contract/changes.md): when a deferred `destroy` applies.
- [Engine and systems in C++](../../reference/cpp/engine-and-systems.md): system parameters and `after`.
- [Input in C++](../../reference/cpp/input.md): `button` and `pointer`.
- [The loop](../../explanation/the-loop.md): why changes inside a system are deferred.
