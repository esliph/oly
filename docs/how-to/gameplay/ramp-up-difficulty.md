# Ramp up the difficulty

[Docs](../../README.md#how-to-guides)

Spawn a wave every five seconds, each with more enemies than the last and faster ones up to a top speed, and start again from the first wave when a new round starts. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`. It also assumes `PLUGINS math` in `cmake/game.cmake` ([math](../../reference/plugins/math.md)).

## Schema

Add to `<game>.oly`:

```
tag Enemy
component Chaser { speed: f32 }
component Difficulty { wave: u32 }
machine flow { menu, playing, gameOver }
```

## Code

The counter lives in a component on an entity scoped to `flow`. Leaving `playing` destroys it, so the next round starts from wave 0.

```cpp
#include <cstdint>
#include <tuple>

#include "oly/app/state.hpp"
#include "oly/app/state_context.hpp"
#include "oly/app/task_context.hpp"
#include "oly/math/curves.hpp"
#include "systems.hpp"

namespace {
  // Initial values, not measured.
  constexpr double WaveSeconds = 5.0;
  constexpr uint32_t FirstWaveEnemies = 2;
  constexpr float BaseSpeed = 80.0f;
  constexpr float TopSpeed = 200.0f;
  constexpr float RampWaves = 10.0f;
  constexpr float EnemySpacing = 40.0f;
}

void spawnWave(oly::app::TaskContext& context) {
  game::Difficulty& difficulty = std::get<1>(context.query<game::Difficulty>().single());
  const uint32_t wave = ++difficulty.wave;

  const uint32_t enemyCount = FirstWaveEnemies + wave;
  const float ramp = oly::math::saturate(oly::math::fraction(0.0f, RampWaves, static_cast<float>(wave)));
  const float speed = oly::math::mix(BaseSpeed, TopSpeed, ramp);

  for (uint32_t index = 0; index < enemyCount; ++index) {
    context.scopeTo(context.spawn(game::Enemy{}, oly::essentials2d::Position{static_cast<float>(index) * EnemySpacing, 0.0f}, game::Chaser{speed}), game::flow);
  }
}

OLY_STATE_HOOK(startWaves) {
  context.scopeTo(context.spawn(game::Difficulty{0}), game::flow);
  context.schedule().scopeTo(context.schedule().every(WaveSeconds, spawnWave), game::flow);
}
```

The speed stops growing at `TopSpeed`, after `RampWaves` waves. `wave` is copied before the loop: each `spawn` is a structural change, and it invalidates the reference `difficulty`.

**Where you own the `Engine`** (native):

```cpp
engine.onEnter(game::playing, "startWaves", startWaves);
```

A counter that must survive the round goes in a `.oly` `resource` instead, read by a system as `Res<game::Difficulty>`.

## In TypeScript

The counter can live in the closure of the hook: each round creates a new closure, so it restarts. Here the speed grows by 10 each wave, with no top speed.

```ts
engine.onEnter(playing, "startWaves", (context) => {
  let wave = 0;

  const waves = context.schedule.every(5, (task) => {
    wave += 1;
    const speed = 80 + wave * 10;

    for (let index = 0; index < 2 + wave; ++index) {
      task.scopeTo(task.spawn([Enemy, Position, Chaser], { "essentials2d::Position": { x: index * 40, y: 0 }, "game::Chaser": { speed } }), flow);
    }
  });

  context.schedule.scopeTo(waves, flow);
});
```

## See also

- [Spawn every N seconds](spawn-every-n-seconds.md): the same task with no counter.
- [Changes and validity](../../reference/contract/changes.md): which references a structural change invalidates.
- [Schedule](../../reference/contract/schedule.md) and [States](../../reference/contract/states.md).
- [States and scope](../../explanation/states-and-scope.md).
