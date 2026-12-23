# 2. Add enemies

[Tutorial](README.md) · Previous: [1. Create the game](1-create-the-game.md) · Next: [3. Chase the player](3-chase-the-player.md)

## What we will build

Three red enemies that bounce off the walls of the arena, next to the white player, who now stays inside the arena too. We declare a new tag and our first component with fields, write a second gameplay system, and copy and draw two kinds of entity.

## Before you start

We start from the game as [part 1](1-create-the-game.md) left it, in the folder `<game>`.

## 1. Declare the enemy

An enemy is an entity with the tag `Enemy` and a velocity. We replace `<game>.oly` with:

```
tag Player
tag Enemy
component Velocity { x: f32, y: f32 }
action move: axis2d
```

`Velocity` is a component with two fields of type `f32`. The build turns it into `struct Velocity { float x; float y; };` in `namespace game`, next to `game::Enemy` ([Schema](../explanation/schema.md)).

We run `./oly build`. We see the build finish with no error, and `game::Velocity` in `build/cmake/<target>_generated/schema.generated.hpp`.

## 2. Share the size of the arena

The gameplay needs the size of the arena to keep entities inside it, and the shell needs it to open the window and to draw. We put the sizes in one header both include. We create `native/arena.hpp`:

```cpp
#pragma once

inline constexpr float ArenaWidth = 640.0f;
inline constexpr float ArenaHeight = 360.0f;
inline constexpr float PlayerSize = 16.0f;
inline constexpr float EnemySize = 12.0f;
```

We run `./oly build`. We see the build finish; nothing includes the header yet.

## 3. Move the enemies

We replace `native/movement.cpp` with:

```cpp
#include <algorithm>

#include "arena.hpp"
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "systems.hpp"

namespace {
  // Pixels per second; an initial value, not measured.
  constexpr float PlayerSpeed = 200.0f;
}

void movePlayer(oly::app::Query<oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Res<const oly::input::ActionMap> actions, const oly::app::StepInfo& step) {
  const oly::input::Axis2dState axis = actions->axis2d(game::move);
  const float distance = PlayerSpeed * step.fixedDeltaTime;

  players.each([&](oly::essentials2d::Position& position) {
    position.x = std::clamp(position.x + axis.x * distance, 0.0f, ArenaWidth);
    position.y = std::clamp(position.y + axis.y * distance, 0.0f, ArenaHeight);
  });
}

OLY_SYSTEM(movePlayer);

void moveEnemies(oly::app::Query<oly::essentials2d::Position, game::Velocity, oly::ecs::With<game::Enemy>> enemies, const oly::app::StepInfo& step) {
  enemies.each([&](oly::essentials2d::Position& position, game::Velocity& velocity) {
    position.x += velocity.x * step.fixedDeltaTime;
    position.y += velocity.y * step.fixedDeltaTime;

    if (position.x < 0.0f || position.x > ArenaWidth) {
      position.x = std::clamp(position.x, 0.0f, ArenaWidth);
      velocity.x = -velocity.x;
    }

    if (position.y < 0.0f || position.y > ArenaHeight) {
      position.y = std::clamp(position.y, 0.0f, ArenaHeight);
      velocity.y = -velocity.y;
    }
  });
}

OLY_SYSTEM(moveEnemies);
```

`movePlayer` now clamps the player to the arena. `moveEnemies` is new: its query visits every entity with a `Position`, a `Velocity` and the tag `Enemy`, and hands the system both components in the order the query names them. Each step it moves the enemy by its velocity, and turns the velocity around when the enemy crosses a wall.

We declare it in `native/systems.hpp`, which becomes:

```cpp
#pragma once

#include "oly/app/system_parameters.hpp"
#include "oly/ecs/query.hpp"
#include "oly/input/action_map.hpp"
#include "schema.generated.hpp"

// Registered by name through OLY_SYSTEM; declared here for a shell that adds them with Engine::addSystem.
void movePlayer(oly::app::Query<oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Res<const oly::input::ActionMap> actions, const oly::app::StepInfo& step);
void moveEnemies(oly::app::Query<oly::essentials2d::Position, game::Velocity, oly::ecs::With<game::Enemy>> enemies, const oly::app::StepInfo& step);
```

We run `./oly build`. We see the build finish: the system exists, but nothing adds it to the engine yet.

## 4. Spawn and draw the enemies

We replace `desktop/main.cpp` with:

```cpp
#include <SDL3/SDL.h>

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
  // What the draw reads: filled in Extract, where a system may read the World, and read in Render, where it may not.
  struct SceneSnapshot {
    std::vector<oly::essentials2d::Position> players;
    std::vector<oly::essentials2d::Position> enemies;
  };

  template <class Kind>
  void copyPositions(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<Kind>>& entities, std::vector<oly::essentials2d::Position>& positions) {
    positions.clear();

    entities.each([&](const oly::essentials2d::Position& position) { positions.push_back(position); });
  }

  void extractScene(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::ExtractInto<SceneSnapshot> scene) {
    copyPositions(players, scene->players);
    copyPositions(enemies, scene->enemies);
  }

  void fillSquares(SDL_Renderer* renderer, const std::vector<oly::essentials2d::Position>& positions, float size) {
    for (const oly::essentials2d::Position& position : positions) {
      const SDL_FRect box{position.x - size / 2, position.y - size / 2, size, size};
      SDL_RenderFillRect(renderer, &box);
    }
  }

  void draw(oly::app::Extracted<SceneSnapshot> scene, oly::app::FrameRes<oly::sdl_renderer::Device> device) {
    SDL_Renderer* renderer = device->renderer();

    SDL_SetRenderDrawColor(renderer, 230, 70, 70, 255);
    fillSquares(renderer, scene->enemies, EnemySize);

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    fillSquares(renderer, scene->players, PlayerSize);
  }

  class MyGame : public oly::native_host::Game {
   public:
    MyGame()
      : Game({"<game>", static_cast<int>(ArenaWidth), static_cast<int>(ArenaHeight)}) {}

    void onStart(oly::app::Engine& engine, oly::native_host::Window& window) override {
      engine.actions().bind(game::move, {oly::input::Key::W, oly::input::Key::S, oly::input::Key::A, oly::input::Key::D});
      engine.addSnapshot<SceneSnapshot>();
      engine.addSystem<&movePlayer>(oly::app::Update{}, "movePlayer");
      engine.addSystem<&moveEnemies>(oly::app::Update{}, "moveEnemies").after("movePlayer");
      engine.addSystem<&extractScene>(oly::app::Extract{}, "extractScene");
      engine.addSystem<&draw>(oly::app::Render{}, "draw");

      engine.world().spawn(game::Player{}, oly::essentials2d::Position{ArenaWidth / 2, ArenaHeight / 2});
      engine.world().spawn(game::Enemy{}, oly::essentials2d::Position{80.0f, 60.0f}, game::Velocity{90.0f, 40.0f});
      engine.world().spawn(game::Enemy{}, oly::essentials2d::Position{560.0f, 300.0f}, game::Velocity{-60.0f, -80.0f});
      engine.world().spawn(game::Enemy{}, oly::essentials2d::Position{560.0f, 60.0f}, game::Velocity{-70.0f, 50.0f});
    }
  };
}

int main(int argumentCount, char** arguments) {
  return oly::native_host::runGame<MyGame>(argumentCount, arguments);
}
```

What changed:

- The window takes its size from `arena.hpp`, and `PlayerSize` moved there.
- The snapshot now holds two kinds of entity, so `PlayerSnapshot` becomes `SceneSnapshot`, with one list per kind, and `extractPlayers` becomes `extractScene`, with one query per kind.
- `copyPositions` copies the positions of one query into one list, and `fillSquares` draws one square per position of a list. `draw` fills the enemies in red and the player in white.
- `onStart` adds `moveEnemies` with `.after("movePlayer")`. Both systems write `Position`, so the engine needs to know which one runs first; without an order, the first frame stops with a message that names the two systems ([Parallel systems](../explanation/parallel-systems.md)).
- `onStart` spawns three enemies, each with a position and a velocity in pixels per second.

We run `./oly run`. We see three red squares that move in straight lines and bounce off the edges of the window, and the white square, which now stops at the edges.

## What we built

The schema declares a second kind of entity, with a component of its own. A second system moves every entity that has that component, in a fixed order after the first, and one snapshot carries both kinds to one draw system.

- [Schema](../explanation/schema.md): tags, components and the generated structs.
- [The ECS model](../explanation/ecs-model.md): why a query names components and filters.
- [Parallel systems](../explanation/parallel-systems.md): why two systems that write the same component need an order.
