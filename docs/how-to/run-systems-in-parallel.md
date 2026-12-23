# Run systems in parallel

[Docs](../README.md#how-to-guides)

Use every core of a desktop: run the systems of a phase side by side, and spread one large query over the threads. It assumes a game made by `oly new <game> --environment native` ([The game template](../reference/game-template.md)). The result of a step does not depend on the number of threads, so a game that is correct on one thread is correct on many.

## 1. Choose the thread count

A desktop game uses every core by default. To choose another count, pass an `EngineConfig` to the `Game` constructor in `desktop/main.cpp`:

```cpp
MyGame()
  : Game({"<game>", LogicalWidth, LogicalHeight}, {.threadCount = 4}) {}
```

`1` runs everything on the calling thread. A test that builds its own `Engine` passes the config there: `oly::app::Engine engine(world, {.threadCount = 0});`, where `0` is every core. The web build has no threads and runs on one.

## 2. Declare only what each system touches

The parameters of a system declare what it reads and writes, and two systems of a fixed-step phase run side by side when neither writes what the other touches. Take `const T` in `Query`, `Lookup` and `Res` for what the system only reads. A system with `Commands` or `Tasks` runs alone in its phase, and one with `oly::ecs::World&` conflicts with every other system of its phase. The `Render` phase runs on the calling thread.

## 3. Order the systems that conflict

Two systems of one phase that conflict need a constraint, or the first frame stops and names both and the type they share:

```cpp
engine.addSystem<&moveSwarm>(oly::app::Update{}, "moveSwarm").after<&movePlayer>();
```

Two systems that no step can run together need no constraint. Restrict both to states of one machine, with no state in common:

```cpp
engine.addSystem<&driftSwarm>(oly::app::Update{}, "driftSwarm").inStates({game::menu, game::gameOver});
engine.addSystem<&chaseSwarm>(oly::app::Update{}, "chaseSwarm").inStates({game::playing});
```

## 4. Spread one large query over the threads

`eachParallel` splits the rows of a query parameter into blocks and runs the blocks on the pool. The callback takes the block's context first. A block records deferred changes through `block.commands()` and events through `block.emit`, and they apply in block order, as on one thread.

With this in `<game>.oly`:

```
tag Enemy
component Chaser { speed: f32 }
event PlayerTouched { enemy: entity }
```

The enemies move toward the player, and the ones that reach it report it and go:

```cpp
#include <cmath>
#include <tuple>

#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "systems.hpp"

namespace {
  // Pixels; an initial value, not measured.
  constexpr float ReachDistance = 8.0f;
}

void moveSwarm(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<oly::essentials2d::Position, const game::Chaser, oly::ecs::With<game::Enemy>> enemies, const oly::app::StepInfo& step) {
  auto player = players.trySingle();

  if (!player) {
    return;
  }

  const oly::essentials2d::Position target = std::get<1>(*player);
  const float deltaTime = step.fixedDeltaTime;

  enemies.eachParallel([&](oly::app::BlockContext<oly::app::NoOutput>& block, oly::ecs::Entity enemy, oly::essentials2d::Position& position, const game::Chaser& chaser) {
    const float deltaX = target.x - position.x;
    const float deltaY = target.y - position.y;
    const float distance = std::sqrt(deltaX * deltaX + deltaY * deltaY);

    if (distance < ReachDistance) {
      block.emit(game::PlayerTouched{enemy});
      block.commands().destroy(enemy);
      return;
    }

    const float stepLength = chaser.speed * deltaTime / distance;
    position.x += deltaX * stepLength;
    position.y += deltaY * stepLength;
  });
}

OLY_SYSTEM(moveSwarm);
```

The callback reads `target` and `deltaTime`, copied before the loop, and writes only its own row. A value the rest of the system needs after the loop goes out through `block.output`, with the type as the template argument: `eachParallel<Hit>(...)` returns the outputs of every block, in block order.

## 5. Read a neighbour

A callback cannot read from another entity a component its loop writes: another thread may be writing that row. A debug build stops with a message when the `Query` of the loop writes the component, and never when the callback writes it through a `Lookup<T>`; a release build does not check. Copy the component before the loop, and read the copy.

With this in `<game>.oly`:

```
component PreviousPosition { x: f32, y: f32 }
component Follower { leader: entity, speed: f32 }
```

Each follower moves toward its leader, which may be a follower too:

```cpp
void followLeaders(
  oly::app::Query<const oly::essentials2d::Position, game::PreviousPosition> copies,
  oly::app::Query<oly::essentials2d::Position, const game::Follower> followers,
  oly::app::Lookup<const game::PreviousPosition> previousPositions,
  const oly::app::StepInfo& step) {
  const float deltaTime = step.fixedDeltaTime;

  copies.eachParallel([](oly::app::BlockContext<oly::app::NoOutput>&, const oly::essentials2d::Position& position, game::PreviousPosition& previous) {
    previous = {position.x, position.y};
  });

  followers.eachParallel([&](oly::app::BlockContext<oly::app::NoOutput>&, oly::essentials2d::Position& position, const game::Follower& follower) {
    const game::PreviousPosition* leader = previousPositions.tryGet(follower.leader);

    if (leader == nullptr) {
      return;
    }

    position.x += (leader->x - position.x) * follower.speed * deltaTime;
    position.y += (leader->y - position.y) * follower.speed * deltaTime;
  });
}

OLY_SYSTEM(followLeaders);
```

The second loop writes `Position` and only reads `PreviousPosition`, so its blocks may read the copy of any entity. Every entity that can be a leader needs a `PreviousPosition`. When the loop needs one value for all rows, such as the position of the player, copy it into a local variable or a resource instead, as in step 4.

## 6. See where the time goes

Turn timing on and read, after a frame, the thread and the time of each system:

```cpp
engine.setTimingEnabled(true);
```

`engine.systemTimings()` gives one entry per system, with its `thread`, its time and its number of `blocks`; `engine.blockTimings(system)` gives the threads that took blocks of its parallel queries.

## See also

- [Parallel systems](../reference/contract/parallel.md): declared access, which systems are ordered, and the rules of a parallel callback.
- [Engine and systems in C++](../reference/cpp/engine-and-systems.md): `EngineConfig`, `eachParallel`, `BlockContext` and the timings.
- [Parallel systems](../explanation/parallel-systems.md): why systems declare what they touch.
- [Keep the hot path fast](keep-the-hot-path-fast.md).
