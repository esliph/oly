# Move to a point

[Docs](../../README.md#how-to-guides)

Send an entity to a point, slow it down as it gets close, and stop it exactly there. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`. It also assumes `PLUGINS math` in `cmake/game.cmake` ([math](../../reference/plugins/math.md)).

## Schema

Add to `<game>.oly`:

```
component Destination { point: math::Vector2 }
```

## Code

The component is the order: the system moves each entity that has one, and removes it on arrival.

```cpp
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/math/curves.hpp"
#include "oly/math/vector.hpp"
#include "systems.hpp"

namespace {
  // Pixels and pixels per second; initial values, not measured.
  constexpr float SlowRadius = 80.0f;
  constexpr float MinSpeed = 40.0f;
  constexpr float MaxSpeed = 200.0f;
}

void moveToDestination(oly::app::Query<oly::essentials2d::Position, const game::Destination> movers, oly::app::Commands commands, const oly::app::StepInfo& step) {
  movers.each([&](oly::ecs::Entity entity, oly::essentials2d::Position& position, const game::Destination& destination) {
    const oly::math::Vector2 from = oly::math::vectorOf(position);
    const float remaining = oly::math::distance(from, destination.point);
    const float speed = remaining < SlowRadius ? oly::math::remap(remaining, 0.0f, SlowRadius, MinSpeed, MaxSpeed) : MaxSpeed;
    const oly::math::Vector2 moved = oly::math::moveTowards(from, destination.point, speed * step.fixedDeltaTime);

    position = oly::essentials2d::Position{moved.x, moved.y};

    // An exact comparison works: on arrival moveTowards returns the target itself.
    if (moved.x == destination.point.x && moved.y == destination.point.y) {
      commands.remove<game::Destination>(entity);
    }
  });
}

OLY_SYSTEM(moveToDestination);
```

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&moveToDestination>(oly::app::Update{}, "moveToDestination").after<&movePlayer>();

engine.world().spawn(oly::essentials2d::Position{0.0f, 0.0f}, game::Destination{{320.0f, 180.0f}});
```

`movePlayer` of the template writes `Position` in the same phase, so `moveToDestination` needs the constraint `after`.

For an entity that another system pushes or that collides, write a velocity to `Body` instead of the `Position`: [Steer a homing projectile](homing-projectile.md).

## See also

- [math](../../reference/plugins/math.md): `moveTowards`, `distance` and `remap`.
- [Find the nearest entity](find-the-nearest-entity.md): choose where to go.
