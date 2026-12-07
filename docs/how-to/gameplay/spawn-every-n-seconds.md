# Spawn every N seconds

[Docs](../../README.md#how-to-guides)

Spawn an enemy every two seconds while the game is in `playing`, and stop when it leaves, with no clean-up code. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`.

## Schema

Add to `<game>.oly`:

```
tag Enemy
machine flow { menu, playing, gameOver }
```

## Code

The hook starts a repeating task when the game enters `playing`. The task and every enemy it spawns are scoped to the machine `flow`, so they go when `flow` leaves `playing`.

```cpp
#include "oly/app/state.hpp"
#include "oly/app/state_context.hpp"
#include "oly/app/task_context.hpp"
#include "systems.hpp"

namespace {
  // An initial value, not measured.
  constexpr double SpawnSeconds = 2.0;
}

void spawnEnemy(oly::app::TaskContext& context) {
  context.scopeTo(context.spawn(game::Enemy{}, oly::essentials2d::Position{0.0f, 0.0f}), game::flow);
}

OLY_STATE_HOOK(startSpawner) {
  context.schedule().scopeTo(context.schedule().every(SpawnSeconds, spawnEnemy), game::flow);
}
```

**Where you own the `Engine`** (native):

```cpp
engine.onEnter(game::playing, "startSpawner", startSpawner);
```

The schedule runs on the game clock: it stops while the game is paused. To place each enemy somewhere else, see [Spawn at random positions](random-spawn-positions.md).

## In TypeScript

The task is a closure, so it needs no function of its own:

```ts
engine.onEnter(playing, "startSpawner", (context) => {
  const spawner = context.schedule.every(2, (task) => {
    task.scopeTo(task.spawn([Enemy, Position], { "essentials2d::Position": { x: 0, y: 0 } }), flow);
  });

  context.schedule.scopeTo(spawner, flow);
});
```

## See also

- [Schedule](../../reference/contract/schedule.md): when `every` fires and what scope cancels.
- [States](../../reference/contract/states.md): scope and clean-up.
- [Schedule in C++](../../reference/cpp/schedule.md) and [States in C++](../../reference/cpp/states.md).
- [The game clock](../../explanation/game-clock.md) and [States and scope](../../explanation/states-and-scope.md).
