# Drop loot by chance

[Docs](../../README.md#how-to-guides)

Drop a coin near a dying enemy, one time in four. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`. It also assumes `PLUGINS math` in `cmake/game.cmake` ([math](../../reference/plugins/math.md)), and the `EnemyDied` event of [Apply damage and handle death](health-damage-and-death.md), whose `dropCoin` this handler replaces.

## Schema

Add to `<game>.oly`:

```
tag Coin
resource Loot { random: math::Random }
event EnemyDied { entity: entity, x: f32, y: f32 }
```

## Code

The generator is a field of a resource, so a test that inserts the same seed gets the same drops, and a save keeps the place in the sequence.

```cpp
#include "oly/app/handler.hpp"
#include "oly/math/random.hpp"
#include "oly/math/vector.hpp"
#include "systems.hpp"

namespace {
  // Initial values, not measured.
  constexpr float DropProbability = 0.25f;
  constexpr float DropSpread = 12.0f;
}

OLY_HANDLER(dropLoot, game::EnemyDied) {
  oly::math::Random& random = context.resource<game::Loot>().random;

  for (const game::EnemyDied& died : events) {
    if (!oly::math::chance(random, DropProbability)) {
      continue;
    }

    const oly::math::Vector2 offset = oly::math::between(random, {-DropSpread, -DropSpread}, {DropSpread, DropSpread});

    context.spawn(game::Coin{}, oly::essentials2d::Position{died.x + offset.x, died.y + offset.y});
  }
}
```

**Where you own the `Engine`** (native):

```cpp
engine.world().insertResource(game::Loot{.random = {42}});
engine.on<game::EnemyDied>("dropLoot", [](oly::app::HandlerContext& context) { dropLoot(context, context.events<game::EnemyDied>()); });
```

To pick one of several items, draw its index with `below`.

## See also

- [math](../../reference/plugins/math.md): `Random`, `chance` and `between`.
- [Collect pickups](pickups.md): what happens to the coin.
- [Spawn at random positions](random-spawn-positions.md): a generator in a system.
