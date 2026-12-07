# Collect pickups

[Docs](../../README.md#how-to-guides)

Collect a coin when the player touches it: the coin goes away and the score goes up. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`.

## Schema

Add to `<game>.oly`:

```
tag Coin
component Collider { radius: f32 }
component Score { coins: i32 }
event CoinCollected { coin: entity }
```

## Code

A system detects the overlap and emits an event; a handler collects.

```cpp
#include <tuple>

#include "oly/app/handler.hpp"
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "systems.hpp"

void touchCoins(oly::app::Query<const oly::essentials2d::Position, const game::Collider, oly::ecs::With<game::Player>> players, oly::app::Query<const oly::essentials2d::Position, const game::Collider, oly::ecs::With<game::Coin>> coins, oly::app::Events<game::CoinCollected> coinCollected) {
  auto player = players.trySingle();

  if (!player) {
    return;
  }

  const oly::essentials2d::Position origin = std::get<1>(*player);
  const float reach = std::get<2>(*player).radius;

  coins.each([&](oly::ecs::Entity coin, const oly::essentials2d::Position& position, const game::Collider& collider) {
    const float deltaX = position.x - origin.x;
    const float deltaY = position.y - origin.y;
    const float radii = reach + collider.radius;

    if (deltaX * deltaX + deltaY * deltaY <= radii * radii) {
      coinCollected.emit(game::CoinCollected{coin});
    }
  });
}

OLY_SYSTEM(touchCoins);

OLY_HANDLER(collect, game::CoinCollected) {
  for (const game::CoinCollected& collected : events) {
    if (context.isAlive(collected.coin)) {
      context.destroy(collected.coin);
      std::get<1>(context.query<game::Score>().single()).coins += 1;
    }
  }
}
```

The `isAlive` check makes a second event for the same coin do nothing: events are not deduplicated.

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&touchCoins>(oly::app::UpdateAfter{}, "touchCoins");
engine.on<game::CoinCollected>("collect", [](oly::app::HandlerContext& context) { collect(context, context.events<game::CoinCollected>()); });

engine.world().spawn(game::Score{0});
```

The player needs a `Collider`: add it where the template spawns the player.

## In TypeScript

The overlap loop reads the coins by block:

```ts
engine.addSystem(Phase.UpdateAfter, "touchCoins", (context) => {
  const player = context.query({ read: [Position, Collider], with: [Player] }).trySingle();

  if (player === null) {
    return;
  }

  const { x, y } = player.get(Position);
  const reach = player.get(Collider).radius;

  context.query({ read: [Position, Collider], with: [Coin] }).eachBlock((block) => {
    const position = block.read(Position);
    const collider = block.read(Collider);

    for (let row = 0; row < block.count; ++row) {
      const deltaX = position.x.get(row) - x;
      const deltaY = position.y.get(row) - y;
      const radii = reach + collider.radius.get(row);

      if (deltaX * deltaX + deltaY * deltaY <= radii * radii) {
        context.emit(CoinCollected, { coin: block.entity(row) });
      }
    }
  });
});
```

## See also

- [Events](../../reference/contract/events.md): when the handler runs and why it may see a coin twice.
- [Events in C++](../../reference/cpp/events.md): `Events<E>` and `OLY_HANDLER`.
- [Apply damage and handle death](health-damage-and-death.md): several handlers of one event.
