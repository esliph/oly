# Spawn at random positions

[Docs](../../README.md#how-to-guides)

Spawn an enemy at a random point on the edge of the screen every two seconds, with a sequence a test can repeat. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`.

## Schema

Add to `<game>.oly`:

```
tag Enemy
resource SpawnClock { remaining: f32 }
```

## Code

The generator is a World resource with a fixed seed, so a test that inserts the same seed gets the same positions. A system takes it as `Res`.

```cpp
#include <cstdint>
#include <random>

#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "systems.hpp"

namespace {
  // The template's logical size, and an interval not measured.
  constexpr float WorldWidth = 640.0f;
  constexpr float WorldHeight = 360.0f;
  constexpr float SpawnSeconds = 2.0f;

  oly::essentials2d::Position edgePoint(std::minstd_rand& random) {
    const uint32_t side = random() % 4;
    const float along = static_cast<float>(random() % 10000) / 10000.0f;

    switch (side) {
      case 0:
        return {along * WorldWidth, 0.0f};
      case 1:
        return {WorldWidth, along * WorldHeight};
      case 2:
        return {along * WorldWidth, WorldHeight};
      default:
        return {0.0f, along * WorldHeight};
    }
  }
}

void spawnAtEdges(oly::app::Res<game::SpawnClock> clock, oly::app::Res<std::minstd_rand> random, oly::app::Commands commands, const oly::app::StepInfo& step) {
  clock->remaining -= step.fixedDeltaTime;

  if (clock->remaining > 0.0f) {
    return;
  }

  clock->remaining += SpawnSeconds;
  commands.spawn(game::Enemy{}, edgePoint(*random));
}

OLY_SYSTEM(spawnAtEdges);
```

`std::minstd_rand` gives the same sequence in every standard library; the `std::*_distribution` classes do not, hence `% n`.

**Where you own the `Engine`** (native):

```cpp
engine.world().insertResource(std::minstd_rand(42));
engine.world().insertResource(game::SpawnClock{2.0f});
engine.addSystem<&spawnAtEdges>(oly::app::Update{}, "spawnAtEdges");
```

A save holds `SpawnClock`, which the schema declares, but not the generator. To restore the same sequence after a load, keep the generator's state in a `.oly` resource too.

## In TypeScript

Inject the random source, so a test passes a fixed sequence and the game passes `Math.random`:

```ts
function edgePoint(random: () => number): { x: number; y: number } {
  const side = Math.floor(random() * 4);
  const along = random();

  if (side === 0) {
    return { x: along * WorldWidth, y: 0 };
  }
  if (side === 1) {
    return { x: WorldWidth, y: along * WorldHeight };
  }
  if (side === 2) {
    return { x: along * WorldWidth, y: WorldHeight };
  }

  return { x: 0, y: along * WorldHeight };
}
```

## See also

- [World and entities in C++](../../reference/cpp/world-and-entities.md): resources.
- [Save and restore](../save-and-restore.md): what a save holds.
- [Test a desktop game](../test-a-desktop-game.md): set the seed in a test.
