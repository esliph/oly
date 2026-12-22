# 4. Spawn on a timer

[Tutorial](README.md) · Previous: [3. Chase the player](3-chase-the-player.md) · Next: [5. Damage and health](5-damage-and-health.md)

## What we will build

Enemies that arrive in waves from the corners of the arena, every three seconds, each wave larger and faster than the last, with a yellow pickup per wave. We schedule a task on the game clock and keep the difficulty on an entity that the task changes.

## Before you start

We start from the game as [part 3](3-chase-the-player.md) left it.

## 1. Declare the pickup and the difficulty

We replace `<game>.oly` with:

```
tag Player
tag Enemy
tag Pickup
component Velocity { x: f32, y: f32 }
component Difficulty { wave: u32, enemySpeed: f32 }
action move: axis2d
```

`Difficulty` holds the number of the last wave and the speed of the enemies. It lives on an entity of its own, because the task that changes it reaches the World through its context, and a context reads components, not resources ([The game clock](../explanation/game-clock.md)).

We add the size of a pickup to `native/arena.hpp`, which becomes:

```cpp
#pragma once

inline constexpr float ArenaWidth = 640.0f;
inline constexpr float ArenaHeight = 360.0f;
inline constexpr float PlayerSize = 16.0f;
inline constexpr float EnemySize = 12.0f;
inline constexpr float PickupSize = 8.0f;
```

We run `./oly build`. We see the build finish, and `game::Pickup` and `game::Difficulty` in the generated header.

## 2. Write the spawner

We create `native/spawning.cpp`:

```cpp
#include <array>
#include <cstdint>
#include <tuple>

#include "arena.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/task_context.hpp"
#include "systems.hpp"

namespace {
  // Initial values, not measured.
  constexpr double WaveSeconds = 3.0;
  constexpr float BaseEnemySpeed = 40.0f;
  constexpr float SpeedPerWave = 8.0f;

  constexpr std::array<oly::essentials2d::Position, 4> Corners{{{0.0f, 0.0f}, {ArenaWidth, 0.0f}, {ArenaWidth, ArenaHeight}, {0.0f, ArenaHeight}}};
  constexpr std::array<oly::essentials2d::Position, 4> PickupSpots{{{160.0f, 90.0f}, {480.0f, 270.0f}, {480.0f, 90.0f}, {160.0f, 270.0f}}};

  void spawnWave(oly::app::TaskContext& context) {
    game::Difficulty& difficulty = std::get<1>(context.query<game::Difficulty>().single());
    difficulty.wave += 1;
    difficulty.enemySpeed = BaseEnemySpeed + SpeedPerWave * static_cast<float>(difficulty.wave);

    // A spawn invalidates every reference into the World, so the wave is copied before the first one.
    const uint32_t wave = difficulty.wave;

    for (uint32_t index = 0; index < wave; ++index) {
      context.spawn(game::Enemy{}, Corners[(wave + index) % Corners.size()], game::Velocity{0.0f, 0.0f});
    }

    context.spawn(game::Pickup{}, PickupSpots[wave % PickupSpots.size()]);
  }
}

void startRound(oly::app::Engine& engine) {
  engine.world().spawn(game::Player{}, oly::essentials2d::Position{ArenaWidth / 2, ArenaHeight / 2});
  engine.world().spawn(game::Difficulty{0, BaseEnemySpeed});
  engine.schedule().every(WaveSeconds, spawnWave);
}
```

The file has two parts:

- `spawnWave` is a task: a function the engine calls from its schedule, with a `TaskContext`. The context queries the World and spawns into it directly. The task finds the one `Difficulty` with `single()`, raises the wave and the speed, then spawns as many enemies as the wave number, each at a corner, and one pickup.
- `startRound` spawns the player and the `Difficulty`, then asks the schedule to call `spawnWave` every `WaveSeconds` seconds of game time. The first call comes `WaveSeconds` after the round starts.

The enemies start with a zero velocity; `chasePlayer` points them at the player in the next step.

We run `./oly build`. We see the build finish; nothing calls `startRound` yet.

## 3. Read the speed in the chase

We replace `native/chase.cpp` with:

```cpp
#include <cmath>
#include <tuple>

#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "systems.hpp"

void chasePlayer(oly::app::Query<game::Velocity, const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<const game::Difficulty> difficulties) {
  const oly::essentials2d::Position target = std::get<1>(players.single());
  const float speed = std::get<1>(difficulties.single()).enemySpeed;

  enemies.each([&](game::Velocity& velocity, const oly::essentials2d::Position& position) {
    const float deltaX = target.x - position.x;
    const float deltaY = target.y - position.y;
    const float distance = std::sqrt(deltaX * deltaX + deltaY * deltaY);

    if (distance == 0.0f) {
      return;
    }

    velocity.x = deltaX / distance * speed;
    velocity.y = deltaY / distance * speed;
  });
}

OLY_SYSTEM(chasePlayer);
```

The constant `EnemySpeed` is gone. A third query reads the `Difficulty`, and every enemy takes its speed from it, so a new wave also speeds up the enemies already in the arena.

We declare the new parameter and `startRound` in `native/systems.hpp`, which becomes:

```cpp
#pragma once

#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/ecs/query.hpp"
#include "oly/input/action_map.hpp"
#include "schema.generated.hpp"

// Registered by name through OLY_SYSTEM; declared here for a shell that adds them with Engine::addSystem.
void movePlayer(oly::app::Query<oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Res<const oly::input::ActionMap> actions, const oly::app::StepInfo& step);
void moveEnemies(oly::app::Query<oly::essentials2d::Position, game::Velocity, oly::ecs::With<game::Enemy>> enemies, const oly::app::StepInfo& step);
void chasePlayer(oly::app::Query<game::Velocity, const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<const game::Difficulty> difficulties);

void startRound(oly::app::Engine& engine);
```

We run `./oly build`. We see the build finish. We do not run the game yet: the chase now expects one `Difficulty`, and only `startRound` spawns it.

## 4. Start the round from the shell

In `desktop/main.cpp`, `SceneSnapshot` gets a list of pickups, `extractScene` takes a third query to fill it, and `draw` fills the pickups in yellow, first, so the other squares cover them:

```cpp
  // What the draw reads: filled in Extract, where a system may read the World, and read in Render, where it may not.
  struct SceneSnapshot {
    std::vector<oly::essentials2d::Position> players;
    std::vector<oly::essentials2d::Position> enemies;
    std::vector<oly::essentials2d::Position> pickups;
  };

  void extractScene(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Pickup>> pickups, oly::app::ExtractInto<SceneSnapshot> scene) {
    copyPositions(players, scene->players);
    copyPositions(enemies, scene->enemies);
    copyPositions(pickups, scene->pickups);
  }

  void draw(oly::app::Extracted<SceneSnapshot> scene, oly::app::FrameRes<oly::sdl_renderer::Device> device) {
    SDL_Renderer* renderer = device->renderer();

    SDL_SetRenderDrawColor(renderer, 240, 200, 60, 255);
    fillSquares(renderer, scene->pickups, PickupSize);

    SDL_SetRenderDrawColor(renderer, 230, 70, 70, 255);
    fillSquares(renderer, scene->enemies, EnemySize);

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    fillSquares(renderer, scene->players, PlayerSize);
  }
```

`onStart` no longer spawns: `startRound` does it, together with the schedule. `onStart` becomes:

```cpp
    void onStart(oly::app::Engine& engine, oly::native_host::Window& window) override {
      engine.actions().bind(game::move, {oly::input::Key::W, oly::input::Key::S, oly::input::Key::A, oly::input::Key::D});
      engine.addSnapshot<SceneSnapshot>();
      engine.addSystem<&movePlayer>(oly::app::Update{}, "movePlayer");
      engine.addSystem<&chasePlayer>(oly::app::Update{}, "chasePlayer").after("movePlayer");
      engine.addSystem<&moveEnemies>(oly::app::Update{}, "moveEnemies").after("chasePlayer");
      engine.addSystem<&extractScene>(oly::app::Extract{}, "extractScene");
      engine.addSystem<&draw>(oly::app::Render{}, "draw");

      startRound(engine);
    }
```

We run `./oly run`. We see the white square alone for three seconds. Then one red square comes from a corner and a yellow square appears; three seconds later two more red squares come, then three, each wave a little faster. The yellow squares stay where they appear: nothing collects them yet, and the enemies pass through the player.

## What we built

A task on the game clock that runs every three seconds, spawns a wave and raises the difficulty, which the chase reads every step. The shell only starts the round.

- [The game clock](../explanation/game-clock.md): why a task on the schedule instead of a timer we count ourselves.
- [The loop](../explanation/the-loop.md): when in the step the tasks run.
- [The ECS model](../explanation/ecs-model.md): why a spawn moves rows and invalidates references.
