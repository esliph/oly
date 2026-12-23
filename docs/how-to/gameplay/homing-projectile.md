# Steer a homing projectile

[Docs](../../README.md#how-to-guides)

Steer a missile toward its target every step, and destroy it when the target is gone. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`. It also assumes `PLUGINS math physics2d` in `cmake/game.cmake`: [math](../../reference/plugins/math.md) gives the vector operations, and [physics2d](../../reference/plugins/physics2d.md) moves `Position` by `Body`.

## Schema

Add to `<game>.oly`:

```
component Homing { target: entity, speed: f32 }
```

## Code

The target is an `entity` field. `Lookup` reads the target's `Position`, and declares that read for the schedule.

```cpp
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/math/vector.hpp"
#include "systems.hpp"

void steerHoming(oly::app::Query<const oly::essentials2d::Position, const game::Homing, oly::physics2d::Body> missiles, oly::app::Lookup<const oly::essentials2d::Position> positions, oly::app::Commands commands) {
  missiles.each([&](oly::ecs::Entity missile, const oly::essentials2d::Position& position, const game::Homing& homing, oly::physics2d::Body& body) {
    const oly::essentials2d::Position* goal = positions.tryGet(homing.target);

    if (goal == nullptr) {
      commands.destroy(missile);
      return;
    }

    const oly::math::Vector2 toGoal = oly::math::vectorOf(*goal) - oly::math::vectorOf(position);
    const oly::math::Vector2 velocity = oly::math::normalizeOr(toGoal, {0.0f, 0.0f}) * homing.speed;

    body = oly::physics2d::Body{velocity.x, velocity.y};
  });
}

OLY_SYSTEM(steerHoming);
```

`tryGet` returns `nullptr` when the target died or lost its `Position`, so one call replaces `isAlive` and `get`.

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&steerHoming>(oly::app::Update{}, "steerHoming").after<&movePlayer>();
```

`steerHoming` reads the `Position` that `movePlayer` writes in the same phase, hence the constraint. To pick the target when the missile spawns, see [Find the nearest entity](find-the-nearest-entity.md).

## In TypeScript

`context.get` on the target crosses into the WASM once per missile: fine for a few dozen, and a reason to write the system in C++ for thousands ([Keep the hot path fast](../keep-the-hot-path-fast.md)).

```ts
engine.addSystem(Phase.Update, "steerHoming", (context) => {
  context.query({ read: [Position, Homing], write: [Body] }).eachBlock((block) => {
    const position = block.read(Position);
    const homing = block.read(Homing);
    const body = block.write(Body);

    for (let row = 0; row < block.count; ++row) {
      const target = homing.target.get(row);

      if (!context.isAlive(target) || !context.has(target, Position)) {
        context.destroy(block.entity(row));
        continue;
      }

      const goal = context.get(target, Position);
      const deltaX = goal.x - position.x.get(row);
      const deltaY = goal.y - position.y.get(row);
      const length = Math.hypot(deltaX, deltaY) || 1;
      body.velocityX.set(row, (deltaX / length) * homing.speed.get(row));
      body.velocityY.set(row, (deltaY / length) * homing.speed.get(row));
    }
  });
});
```

## See also

- [Engine and systems in C++](../../reference/cpp/engine-and-systems.md): the system parameters, `Lookup` among them.
- [Changes and validity](../../reference/contract/changes.md): what an entity handle guarantees after its entity dies.
- [physics2d](../../reference/plugins/physics2d.md): `Body`.
