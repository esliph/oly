# Lead a moving target

[Docs](../../README.md#how-to-guides)

Make a turret fire where its target will be, not where it is. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`. It also assumes `PLUGINS math physics2d` in `cmake/game.cmake` ([math](../../reference/plugins/math.md), [physics2d](../../reference/plugins/physics2d.md)), and the `expire` system of [Fire projectiles with a lifetime](projectile-with-a-lifetime.md).

## Schema

Add to `<game>.oly`:

```
tag Bullet
tag Turret
tag Target
component Lifetime { seconds: f32 }
component Weapon { interval: f32, cooldown: f32 }
```

## Code

`interceptTime` gives the seconds until the hit. The turret holds its fire when the bullet cannot reach the target, or would expire first.

```cpp
#include <cmath>
#include <optional>
#include <tuple>

#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/math/aiming.hpp"
#include "oly/math/vector.hpp"
#include "systems.hpp"

namespace {
  // Pixels per second and seconds; initial values, not measured.
  constexpr float BulletSpeed = 600.0f;
  constexpr float BulletSeconds = 1.5f;
}

void fireAhead(oly::app::Query<const oly::essentials2d::Position, game::Weapon, oly::ecs::With<game::Turret>> turrets, oly::app::Query<const oly::essentials2d::Position, const oly::physics2d::Body, oly::ecs::With<game::Target>> targets, oly::app::Commands commands, const oly::app::StepInfo& step) {
  auto target = targets.trySingle();

  if (!target) {
    return;
  }

  const oly::essentials2d::Position targetPosition = std::get<1>(*target);
  const oly::physics2d::Body targetBody = std::get<2>(*target);
  const oly::math::Vector2 targetVelocity{targetBody.velocityX, targetBody.velocityY};

  turrets.each([&](const oly::essentials2d::Position& position, game::Weapon& weapon) {
    weapon.cooldown = std::fmax(0.0f, weapon.cooldown - step.fixedDeltaTime);

    if (weapon.cooldown > 0.0f) {
      return;
    }

    const oly::math::Vector2 offset = oly::math::vectorOf(targetPosition) - oly::math::vectorOf(position);
    const std::optional<float> time = oly::math::interceptTime(offset, targetVelocity, BulletSpeed);

    if (!time || *time > BulletSeconds) {
      return;
    }

    const oly::math::Vector2 velocity = oly::math::normalizeOr(offset + targetVelocity * *time, {1.0f, 0.0f}) * BulletSpeed;

    weapon.cooldown = weapon.interval;
    commands.spawn(game::Bullet{}, oly::essentials2d::Position{position.x, position.y}, oly::physics2d::Body{velocity.x, velocity.y}, game::Lifetime{BulletSeconds});
  });
}

OLY_SYSTEM(fireAhead);
```

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&expire>(oly::app::Update{}, "expire");
engine.addSystem<&fireAhead>(oly::app::Update{}, "fireAhead").after<&movePlayer>();

engine.world().spawn(game::Turret{}, oly::essentials2d::Position{320.0f, 320.0f}, game::Weapon{0.5f, 0.0f});
engine.world().spawn(game::Target{}, oly::essentials2d::Position{40.0f, 80.0f}, oly::physics2d::Body{120.0f, 0.0f});
```

`fireAhead` reads the `Position` that `movePlayer` writes in the same phase, hence the constraint.

For a bullet that follows the target while it flies, see [Steer a homing projectile](homing-projectile.md).

## See also

- [math](../../reference/plugins/math.md#aiming): `interceptTime`.
- [physics2d](../../reference/plugins/physics2d.md): `Body`.
