# 3. Chase the player

[Tutorial](README.md) · Previous: [2. Add enemies](2-add-enemies.md) · Next: [4. Spawn on a timer](4-spawn-on-a-timer.md)

## What we will build

Enemies that turn toward the player every step and follow them around the arena. We write a system with two queries: one visits the enemies, the other reads the one player.

## Before you start

We start from the game as [part 2](2-add-enemies.md) left it.

## 1. Write the chase

We create `native/chase.cpp`:

```cpp
#include <cmath>
#include <tuple>

#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "systems.hpp"

namespace {
  // Pixels per second; an initial value, not measured.
  constexpr float EnemySpeed = 60.0f;
}

void chasePlayer(oly::app::Query<game::Velocity, const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players) {
  const oly::essentials2d::Position target = std::get<1>(players.single());

  enemies.each([&](game::Velocity& velocity, const oly::essentials2d::Position& position) {
    const float deltaX = target.x - position.x;
    const float deltaY = target.y - position.y;
    const float distance = std::sqrt(deltaX * deltaX + deltaY * deltaY);

    if (distance == 0.0f) {
      return;
    }

    velocity.x = deltaX / distance * EnemySpeed;
    velocity.y = deltaY / distance * EnemySpeed;
  });
}

OLY_SYSTEM(chasePlayer);
```

The two queries differ in what they name:

- `enemies` writes `Velocity` and reads `Position`, which is `const`, on the entities with the tag `Enemy`. The tag is a filter: it picks the entities, and the callback does not receive it.
- `players` reads the `Position` of the entities with the tag `Player`. `single()` returns the one row of the query as a tuple: the `Entity` first, then a reference to each component. `std::get<1>` takes the `Position`, which we copy into `target`.

`single()` expects exactly one row. With no player, or with two, it stops the game with a message that names the query.

For each enemy, the system points the velocity at the player, with the length `EnemySpeed`. It does not move the enemy: `moveEnemies` still does that, after it.

We declare it with one line at the end of `native/systems.hpp`:

```cpp
void chasePlayer(oly::app::Query<game::Velocity, const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players);
```

We run `./oly build`. We see the build finish; nothing adds the system yet.

## 2. Add the chase between the two moves

In `desktop/main.cpp`, `onStart` adds the snapshot and the systems in this order:

```cpp
      engine.addSnapshot<SceneSnapshot>();
      engine.addSystem<&movePlayer>(oly::app::Update{}, "movePlayer");
      engine.addSystem<&chasePlayer>(oly::app::Update{}, "chasePlayer").after("movePlayer");
      engine.addSystem<&moveEnemies>(oly::app::Update{}, "moveEnemies").after("chasePlayer");
      engine.addSystem<&extractScene>(oly::app::Extract{}, "extractScene");
      engine.addSystem<&draw>(oly::app::Render{}, "draw");
```

`chasePlayer` reads the `Position` that `movePlayer` writes, and writes the `Velocity` that `moveEnemies` reads and writes. So it runs after `movePlayer`, where the player has already moved this step, and before `moveEnemies`, which uses the new velocity in the same step ([Parallel systems](../explanation/parallel-systems.md)).

We run `./oly run`. We see the three red squares turn toward the white square and follow it. They move slower than the player, so we can outrun them; when we stop, they gather on us.

## What we built

A system that reads one entity with `single()` and changes every entity of another query. The order of the three `Update` systems decides what each one sees within a step.

- [The ECS model](../explanation/ecs-model.md): why a query with a filter is cheap.
- [Parallel systems](../explanation/parallel-systems.md): why systems that touch the same component run in a declared order.
