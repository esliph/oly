# 5. Damage and health

[Tutorial](README.md) · Previous: [4. Spawn on a timer](4-spawn-on-a-timer.md) · Next: [6. Menu and game over](6-menu-and-game-over.md)

## What we will build

A player with health and a score, shown at the top of the window. An enemy that touches the player disappears and takes one point of health; a pickup the player touches disappears and adds ten points to the score. At zero health the game stops. We test overlaps in a system, send an event, and apply the damage in a handler.

## Before you start

We start from the game as [part 4](4-spawn-on-a-timer.md) left it.

## 1. Declare health, score and the hit

We replace `<game>.oly` with:

```
tag Player
tag Enemy
tag Pickup
component Velocity { x: f32, y: f32 }
component Difficulty { wave: u32, enemySpeed: f32 }
component Health { points: i32 }
component Score { points: u32 }
event Hit { target: entity, damage: i32 }
action move: axis2d
```

`Hit` is an event: a message that a system sends and a handler receives, in the same step. Its field `target` has the type `entity`, a handle to an entity of the World.

We run `./oly build`. We see the build finish, and `struct Hit` in the generated header.

## 2. Give the player health and a score

In `native/spawning.cpp`, the constants start with the health of the player:

```cpp
namespace {
  // Initial values, not measured.
  constexpr int32_t PlayerHealth = 3;
```

`startRound` spawns the player with both new components:

```cpp
void startRound(oly::app::Engine& engine) {
  engine.world().spawn(game::Player{}, oly::essentials2d::Position{ArenaWidth / 2, ArenaHeight / 2}, game::Health{PlayerHealth}, game::Score{0});
  engine.world().spawn(game::Difficulty{0, BaseEnemySpeed});
  engine.schedule().every(WaveSeconds, spawnWave);
}
```

We run `./oly run`. We see the game of part 4: nothing reads the new components yet.

## 3. Write the combat

We create `native/combat.cpp`:

```cpp
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>

#include "arena.hpp"
#include "oly/app/handler.hpp"
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "systems.hpp"

namespace {
  // Initial values, not measured.
  constexpr int32_t EnemyDamage = 1;
  constexpr uint32_t PickupPoints = 10;

  bool overlaps(const oly::essentials2d::Position& first, float firstSize, const oly::essentials2d::Position& second, float secondSize) {
    const float reach = (firstSize + secondSize) / 2;

    return std::abs(first.x - second.x) < reach && std::abs(first.y - second.y) < reach;
  }
}

void touchEnemies(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Commands commands, oly::app::Events<game::Hit> hits) {
  const auto [player, playerPosition] = players.single();

  enemies.each([&](oly::ecs::Entity enemy, const oly::essentials2d::Position& position) {
    if (!overlaps(playerPosition, PlayerSize, position, EnemySize)) {
      return;
    }

    commands.destroy(enemy);
    hits.emit(game::Hit{player, EnemyDamage});
  });
}

OLY_SYSTEM(touchEnemies);

void collectPickups(oly::app::Query<game::Score, const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Pickup>> pickups, oly::app::Commands commands) {
  auto [player, score, playerPosition] = players.single();

  pickups.each([&](oly::ecs::Entity pickup, const oly::essentials2d::Position& position) {
    if (!overlaps(playerPosition, PlayerSize, position, PickupSize)) {
      return;
    }

    commands.destroy(pickup);
    score.points += PickupPoints;
  });
}

OLY_SYSTEM(collectPickups);

OLY_HANDLER(applyDamage, game::Hit) {
  for (const game::Hit& hit : events) {
    if (!context.isAlive(hit.target)) {
      continue;
    }

    game::Health& health = context.get<game::Health>(hit.target);
    health.points = std::max(0, health.points - hit.damage);

    if (health.points == 0) {
      context.pause();
    }
  }
}
```

The file holds two systems and a handler:

- `overlaps` tests two squares, each given by its center and its size.
- `touchEnemies` reads the player with `single()`, which also gives its `Entity`. A callback of `each` that takes an `Entity` first receives the entity of each row. For each enemy on the player, the system destroys the enemy and emits a `Hit` aimed at the player.
- `Commands` defers the destroy: the enemy leaves the World at the end of the phase, not while the query visits it ([The loop](../explanation/the-loop.md)). `Events<game::Hit>` collects the hits of the step.
- `collectPickups` does the same with the pickups, and adds to the `Score` of the player, which its query writes.
- `OLY_HANDLER(applyDamage, game::Hit)` registers a handler: a function that receives every `Hit` of a round at once, in `events`, with a `HandlerContext`. The context changes the World directly. The handler lowers the `Health` of the target, and pauses the game when it reaches zero ([Events](../explanation/events.md)).

The handler checks `isAlive` because an event carries an entity handle, and the entity may be gone by the time the event arrives.

We declare the three functions in `native/systems.hpp`, which becomes:

```cpp
#pragma once

#include <span>

#include "oly/app/engine.hpp"
#include "oly/app/handler.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/ecs/query.hpp"
#include "oly/input/action_map.hpp"
#include "schema.generated.hpp"

// Registered by name through OLY_SYSTEM and OLY_HANDLER; declared here for a shell that adds them with the Engine.
void movePlayer(oly::app::Query<oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Res<const oly::input::ActionMap> actions, const oly::app::StepInfo& step);
void moveEnemies(oly::app::Query<oly::essentials2d::Position, game::Velocity, oly::ecs::With<game::Enemy>> enemies, const oly::app::StepInfo& step);
void chasePlayer(oly::app::Query<game::Velocity, const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<const game::Difficulty> difficulties);
void touchEnemies(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Commands commands, oly::app::Events<game::Hit> hits);
void collectPickups(oly::app::Query<game::Score, const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Pickup>> pickups, oly::app::Commands commands);
void applyDamage(oly::app::HandlerContext& context, std::span<const game::Hit> events);

void startRound(oly::app::Engine& engine);
```

We run `./oly build`. We see the build finish; the shell does not add the new functions yet.

## 4. Show the health and the score

We replace `desktop/main.cpp` with:

```cpp
#include <SDL3/SDL.h>

#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <vector>

#include "arena.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/ecs/query.hpp"
#include "oly/ecs/world.hpp"
#include "oly/native_host/game.hpp"
#include "oly/sdl_renderer/device.hpp"
#include "schema.generated.hpp"
#include "systems.hpp"

namespace {
  struct Hud {
    int32_t health;
    uint32_t score;
  };

  // What the draw reads: filled in Extract, where a system may read the World, and read in Render, where it may not.
  struct SceneSnapshot {
    std::vector<oly::essentials2d::Position> players;
    std::vector<oly::essentials2d::Position> enemies;
    std::vector<oly::essentials2d::Position> pickups;
    std::optional<Hud> hud;
  };

  template <class Kind>
  void copyPositions(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<Kind>>& entities, std::vector<oly::essentials2d::Position>& positions) {
    positions.clear();

    entities.each([&](const oly::essentials2d::Position& position) { positions.push_back(position); });
  }

  void extractScene(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Pickup>> pickups, oly::app::Query<const game::Health, const game::Score, oly::ecs::With<game::Player>> statuses, oly::app::ExtractInto<SceneSnapshot> scene) {
    copyPositions(players, scene->players);
    copyPositions(enemies, scene->enemies);
    copyPositions(pickups, scene->pickups);

    scene->hud.reset();
    statuses.each([&](const game::Health& health, const game::Score& score) { scene->hud = Hud{health.points, score.points}; });
  }

  void fillSquares(SDL_Renderer* renderer, const std::vector<oly::essentials2d::Position>& positions, float size) {
    for (const oly::essentials2d::Position& position : positions) {
      const SDL_FRect box{position.x - size / 2, position.y - size / 2, size, size};
      SDL_RenderFillRect(renderer, &box);
    }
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

  void drawCenteredText(SDL_Renderer* renderer, float y, const std::string& text) {
    const float width = static_cast<float>(text.size() * SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE);

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderDebugText(renderer, (ArenaWidth - width) / 2, y, text.c_str());
  }

  void drawHud(oly::app::Extracted<SceneSnapshot> scene, oly::app::FrameRes<oly::sdl_renderer::Device> device) {
    if (!scene->hud) {
      return;
    }

    drawCenteredText(device->renderer(), 8.0f, std::format("HEALTH {}   SCORE {}", scene->hud->health, scene->hud->score));
  }

  class MyGame : public oly::native_host::Game {
   public:
    MyGame()
      : Game({"<game>", static_cast<int>(ArenaWidth), static_cast<int>(ArenaHeight)}) {}

    void onStart(oly::app::Engine& engine, oly::native_host::Window& window) override {
      engine.actions().bind(game::move, {oly::input::Key::W, oly::input::Key::S, oly::input::Key::A, oly::input::Key::D});
      engine.addSnapshot<SceneSnapshot>();
      engine.addSystem<&movePlayer>(oly::app::Update{}, "movePlayer");
      engine.addSystem<&chasePlayer>(oly::app::Update{}, "chasePlayer").after("movePlayer");
      engine.addSystem<&moveEnemies>(oly::app::Update{}, "moveEnemies").after("chasePlayer");
      engine.addSystem<&touchEnemies>(oly::app::UpdateAfter{}, "touchEnemies");
      engine.addSystem<&collectPickups>(oly::app::UpdateAfter{}, "collectPickups");
      engine.on<game::Hit>("applyDamage", [](oly::app::HandlerContext& context) { applyDamage(context, context.events<game::Hit>()); });
      engine.addSystem<&extractScene>(oly::app::Extract{}, "extractScene");
      engine.addSystem<&draw>(oly::app::Render{}, "draw");
      engine.addSystem<&drawHud>(oly::app::Render{}, "drawHud").after("draw");

      startRound(engine);
    }
  };
}

int main(int argumentCount, char** arguments) {
  return oly::native_host::runGame<MyGame>(argumentCount, arguments);
}
```

What changed:

- `drawCenteredText` writes a line of text in the middle of the arena with the debug font of SDL, whose characters are `SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE` pixels wide.
- `SceneSnapshot` also carries the `Health` and the `Score` of the player, in `hud`, which `extractScene` fills with a fourth query. `hud` is empty when there is no player.
- `drawHud` is a second `Render` system. It writes the two values of the snapshot at the top. Both `Render` systems draw on the device, so they need an order: `.after("draw")` draws the text over the squares.
- `onStart` adds `touchEnemies` and `collectPickups` to `UpdateAfter`, which runs after `Update`, so both see the positions of this step. They touch no component in common, so they need no order.
- `engine.on<game::Hit>` adds `applyDamage` as the handler of `Hit`. The lambda passes the batch of the round to the function.

We run `./oly run`. We see `HEALTH 3   SCORE 0` at the top. A red square that reaches the white one disappears, and the health drops by one; a yellow square we touch disappears, and the score grows by 10. At `HEALTH 0` everything stops moving and no wave comes; we close the window to leave.

## What we built

Two systems that test overlaps after the movement and change the World through deferred commands, an event that carries a hit to a handler, and a handler that applies the damage and pauses the game at zero health. The shell draws the state of the player as text.

- [Events](../explanation/events.md): why a hit is an event in a batch, handled in rounds.
- [The loop](../explanation/the-loop.md): why the destroy waits for the end of the phase, and what a pause stops.
- [The ECS model](../explanation/ecs-model.md): what a structural change costs.
