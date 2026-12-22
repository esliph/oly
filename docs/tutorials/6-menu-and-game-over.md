# 6. Menu and game over

[Tutorial](README.md) · Previous: [5. Damage and health](5-damage-and-health.md) · Next: [7. Test the game](7-test-the-game.md)

## What we will build

A game that opens on a menu, plays a round when we press `Enter`, shows a game over screen when the health reaches zero, and starts a new round on the next `Enter`. We declare a state machine, restrict systems to its states, start the round in a hook, and scope the entities and the wave task to the machine so a change of state clears them.

## Before you start

We start from the game as [part 5](5-damage-and-health.md) left it.

## 1. Declare the start and the flow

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
action start: button
machine flow { menu, playing, gameOver }
```

`start` is a button action. `flow` is a state machine with three states; it is in exactly one of them at a time, and it starts in the first, `menu`. The build generates the machine type `game::Flow`, the handle `game::flow`, and one handle per state: `game::menu`, `game::playing` and `game::gameOver`.

We run `./oly build`. We see the build finish, and `struct Flow {};` and the handles in the generated header.

## 2. Leave the menu

We create `native/flow.cpp`:

```cpp
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "systems.hpp"

void startPlaying(oly::app::Res<const oly::input::ActionMap> actions, oly::app::StateRequest<game::Flow> flow) {
  if (actions->button(game::start).pressed) {
    flow.request(game::playing);
  }
}

OLY_SYSTEM(startPlaying);
```

`button(game::start).pressed` is true in the step the button goes down. `StateRequest<game::Flow>` asks for a change of state of `flow`; the change happens at the end of the step ([States and scope](../explanation/states-and-scope.md)).

We run `./oly build`. We see the build finish; nothing adds the system yet.

## 3. Start each round from the menu

We replace `native/spawning.cpp` with:

```cpp
#include <array>
#include <cstdint>
#include <tuple>

#include "arena.hpp"
#include "oly/app/state.hpp"
#include "oly/app/state_context.hpp"
#include "oly/app/task_context.hpp"
#include "systems.hpp"

namespace {
  // Initial values, not measured.
  constexpr int32_t PlayerHealth = 3;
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
      context.scopeTo(context.spawn(game::Enemy{}, Corners[(wave + index) % Corners.size()], game::Velocity{0.0f, 0.0f}), game::flow);
    }

    context.scopeTo(context.spawn(game::Pickup{}, PickupSpots[wave % PickupSpots.size()]), game::flow);
  }
}

OLY_STATE_HOOK(startRound) {
  context.scopeTo(context.spawn(game::Player{}, oly::essentials2d::Position{ArenaWidth / 2, ArenaHeight / 2}, game::Health{PlayerHealth}, game::Score{0}), game::flow);
  context.scopeTo(context.spawn(game::Difficulty{0, BaseEnemySpeed}), game::flow);
  context.schedule().scopeTo(context.schedule().every(WaveSeconds, spawnWave), game::flow);
}
```

What changed:

- `startRound` is now a state hook: `OLY_STATE_HOOK(startRound)` declares a function that takes a `StateContext` named `context`, and registers it by name. The engine will run it each time `flow` enters `playing`.
- Every entity of the round is scoped to `flow` with `scopeTo`: the player, the difficulty, each enemy and each pickup. When `flow` leaves `playing`, the engine destroys them.
- The wave task is scoped to `flow` too, with `schedule().scopeTo`. When `flow` leaves `playing`, the engine cancels it, so a new round starts with one task, not two.

We declare `startPlaying` and the new `startRound` in `native/systems.hpp`, which becomes:

```cpp
#pragma once

#include <span>

#include "oly/app/handler.hpp"
#include "oly/app/state_context.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/ecs/query.hpp"
#include "oly/input/action_map.hpp"
#include "schema.generated.hpp"

// Registered by name through OLY_SYSTEM, OLY_HANDLER and OLY_STATE_HOOK; declared here for the code that adds them with the Engine.
void movePlayer(oly::app::Query<oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Res<const oly::input::ActionMap> actions, const oly::app::StepInfo& step);
void moveEnemies(oly::app::Query<oly::essentials2d::Position, game::Velocity, oly::ecs::With<game::Enemy>> enemies, const oly::app::StepInfo& step);
void chasePlayer(oly::app::Query<game::Velocity, const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<const game::Difficulty> difficulties);
void touchEnemies(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Commands commands, oly::app::Events<game::Hit> hits);
void collectPickups(oly::app::Query<game::Score, const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Pickup>> pickups, oly::app::Commands commands);
void startPlaying(oly::app::Res<const oly::input::ActionMap> actions, oly::app::StateRequest<game::Flow> flow);
void applyDamage(oly::app::HandlerContext& context, std::span<const game::Hit> events);
void startRound(oly::app::StateContext& context);
```

In `desktop/main.cpp`, two new `Render` systems write the text of the menu and of the game over screen, after `drawHud`:

```cpp
  void drawMenu(oly::app::FrameRes<oly::sdl_renderer::Device> device) {
    drawCenteredText(device->renderer(), ArenaHeight / 2, "PRESS ENTER TO PLAY");
  }

  void drawGameOver(oly::app::FrameRes<oly::sdl_renderer::Device> device) {
    drawCenteredText(device->renderer(), ArenaHeight / 2, "GAME OVER - PRESS ENTER");
  }
```

`onStart` becomes:

```cpp
    void onStart(oly::app::Engine& engine, oly::native_host::Window& window) override {
      engine.actions().bind(game::move, {oly::input::Key::W, oly::input::Key::S, oly::input::Key::A, oly::input::Key::D});
      engine.actions().bind(game::start, oly::input::Key::Enter);
      engine.addSnapshot<SceneSnapshot>();

      engine.addSystem<&startPlaying>(oly::app::Update{}, "startPlaying").inStates({game::menu, game::gameOver});
      engine.addSystem<&movePlayer>(oly::app::Update{}, "movePlayer").inStates({game::playing});
      engine.addSystem<&chasePlayer>(oly::app::Update{}, "chasePlayer").after("movePlayer").inStates({game::playing});
      engine.addSystem<&moveEnemies>(oly::app::Update{}, "moveEnemies").after("chasePlayer").inStates({game::playing});
      engine.addSystem<&touchEnemies>(oly::app::UpdateAfter{}, "touchEnemies").inStates({game::playing});
      engine.addSystem<&collectPickups>(oly::app::UpdateAfter{}, "collectPickups").inStates({game::playing});
      engine.on<game::Hit>("applyDamage", [](oly::app::HandlerContext& context) { applyDamage(context, context.events<game::Hit>()); });
      engine.onEnter(game::playing, "startRound", startRound);

      engine.addSystem<&extractScene>(oly::app::Extract{}, "extractScene");
      engine.addSystem<&draw>(oly::app::Render{}, "draw");
      engine.addSystem<&drawHud>(oly::app::Render{}, "drawHud").after("draw");
      engine.addSystem<&drawMenu>(oly::app::Render{}, "drawMenu").after("drawHud").inStates({game::menu});
      engine.addSystem<&drawGameOver>(oly::app::Render{}, "drawGameOver").after("drawMenu").inStates({game::gameOver});
    }
```

What changed:

- `onStart` binds `Enter` to `start`, and no longer starts the round: `engine.onEnter` runs `startRound` each time `flow` enters `playing`.
- `.inStates(...)` restricts a system to the listed states. The gameplay systems run only in `playing`, so `chasePlayer` and the others never look for a player who is not there. `startPlaying` runs only in `menu` and `gameOver`, and each screen text only in its state.
- `extractScene`, `draw` and `drawHud` run in every state. Out of `playing` there are no entities, so the snapshot is empty and they draw nothing.
- The new systems draw on the device too, so each one is ordered after the `Render` system before it. The engine requires the order even between `drawMenu` and `drawGameOver`, which never run in the same state.

We run `./oly run`. We see `PRESS ENTER TO PLAY` on a black arena. We press `Enter`, and the round starts with `HEALTH 3   SCORE 0`. At `HEALTH 0` everything stops, as in part 5: the handler still pauses the game.

## 4. End the round at zero health

In `native/combat.cpp`, the handler asks for the game over state instead of pausing:

```cpp
OLY_HANDLER(applyDamage, game::Hit) {
  for (const game::Hit& hit : events) {
    if (!context.isAlive(hit.target)) {
      continue;
    }

    game::Health& health = context.get<game::Health>(hit.target);
    health.points = std::max(0, health.points - hit.damage);

    if (health.points == 0) {
      context.requestState(game::gameOver);
    }
  }
}
```

We run `./oly run`. We play a round until the health reaches zero. We see the squares disappear and `GAME OVER - PRESS ENTER` appear. We press `Enter` again, and a new round starts from wave one, with full health and a score of zero.

## What we built

A state machine that drives the game through a menu, a round and a game over screen. Systems run only in their states, a hook starts each round, and the scope of the machine destroys the entities and cancels the task of a round when it ends.

- [States and scope](../explanation/states-and-scope.md): why the states own the clean-up.
- [Input](../explanation/input.md): button actions and when `pressed` is true.
- [The game clock](../explanation/game-clock.md): why a scoped task stops with its state.
