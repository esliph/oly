# 7. Test the game

[Tutorial](README.md) · Previous: [6. Menu and game over](6-menu-and-game-over.md) · Next: [The same game in the browser](web.md)

## What we will build

A test that runs the game without a window: it presses keys, steps the loop with a time we choose, and checks the World after each stage of a round. `./oly test` builds it and runs it next to the test the template already has.

## Before you start

We start from the game as [part 6](6-menu-and-game-over.md) left it.

## 1. Share the gameplay with the test

The test must add the same systems as the shell, so we move them out of `onStart`. We create `native/gameplay.hpp`:

```cpp
#pragma once

#include "oly/app/engine.hpp"

// The bindings, systems, handlers and hooks of the game, shared by the desktop shell and the test.
void addGameplay(oly::app::Engine& engine);
```

and `native/gameplay.cpp`:

```cpp
#include "gameplay.hpp"

#include "oly/input/physical_button.hpp"
#include "schema.generated.hpp"
#include "systems.hpp"

void addGameplay(oly::app::Engine& engine) {
  engine.actions().bind(game::move, {oly::input::Key::W, oly::input::Key::S, oly::input::Key::A, oly::input::Key::D});
  engine.actions().bind(game::start, oly::input::Key::Enter);

  engine.addSystem<&startPlaying>(oly::app::Update{}, "startPlaying").inStates({game::menu, game::gameOver});
  engine.addSystem<&movePlayer>(oly::app::Update{}, "movePlayer").inStates({game::playing});
  engine.addSystem<&chasePlayer>(oly::app::Update{}, "chasePlayer").after("movePlayer").inStates({game::playing});
  engine.addSystem<&moveEnemies>(oly::app::Update{}, "moveEnemies").after("chasePlayer").inStates({game::playing});
  engine.addSystem<&touchEnemies>(oly::app::UpdateAfter{}, "touchEnemies").inStates({game::playing});
  engine.addSystem<&collectPickups>(oly::app::UpdateAfter{}, "collectPickups").inStates({game::playing});
  engine.on<game::Hit>("applyDamage", [](oly::app::HandlerContext& context) { applyDamage(context, context.events<game::Hit>()); });
  engine.onEnter(game::playing, "startRound", startRound);
}
```

The body is the gameplay half of the `onStart` of part 6, unchanged.

We run `./oly build`. We see the build finish; the shell does not call `addGameplay` yet.

## 2. Keep only the drawing in the shell

In `desktop/main.cpp`, the includes name `gameplay.hpp` instead of `systems.hpp`:

```cpp
#include "arena.hpp"
#include "gameplay.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/ecs/query.hpp"
#include "oly/ecs/world.hpp"
#include "oly/native_host/game.hpp"
#include "oly/sdl_renderer/device.hpp"
#include "schema.generated.hpp"
```

and `onStart` becomes:

```cpp
    void onStart(oly::app::Engine& engine, oly::native_host::Window& window) override {
      addGameplay(engine);

      engine.addSnapshot<SceneSnapshot>();
      engine.addSystem<&extractScene>(oly::app::Extract{}, "extractScene");
      engine.addSystem<&draw>(oly::app::Render{}, "draw");
      engine.addSystem<&drawHud>(oly::app::Render{}, "drawHud").after("draw");
      engine.addSystem<&drawMenu>(oly::app::Render{}, "drawMenu").after("drawHud").inStates({game::menu});
      engine.addSystem<&drawGameOver>(oly::app::Render{}, "drawGameOver").after("drawMenu").inStates({game::gameOver});
    }
```

We run `./oly run`. We see the game play as in part 6.

## 3. Write the test

We create `tests/gameplay.cpp`:

```cpp
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <tuple>

#include "gameplay.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/ecs/world.hpp"
#include "schema.generated.hpp"

namespace {
  constexpr int StepsPerSecond = 60;
  constexpr float StartX = 320.0f;
  constexpr float PlayerSpeed = 200.0f;
  constexpr int32_t PlayerHealth = 3;
  constexpr float Tolerance = 1e-3f;

  // The default fixedHz is StepsPerSecond, so each call runs one fixed step.
  void runSteps(oly::app::Engine& engine, int& step, int count) {
    for (int index = 0; index < count; ++index) {
      ++step;
      engine.frame(static_cast<double>(step) / StepsPerSecond);
    }
  }

  int fail(const char* message) {
    std::fprintf(stderr, "%s\n", message);
    return 1;
  }
}

int main() {
  oly::ecs::World world;
  oly::app::Engine engine(world);
  oly::app::setUpGame(engine);
  addGameplay(engine);

  auto& players = world.query<const oly::essentials2d::Position, const game::Health>(oly::ecs::With<game::Player>{});
  int step = 0;
  engine.frame(0.0);

  engine.actions().buttonDown(oly::input::Key::Enter);
  runSteps(engine, step, 1);
  engine.actions().buttonUp(oly::input::Key::Enter);

  if (engine.state(game::flow) != game::playing) {
    return fail("Enter did not start a round");
  }

  engine.actions().buttonDown(oly::input::Key::D);
  runSteps(engine, step, StepsPerSecond);
  engine.actions().buttonUp(oly::input::Key::D);

  if (std::abs(std::get<1>(players.single()).x - (StartX + PlayerSpeed)) > Tolerance) {
    return fail("holding D for one second did not move the player right by its speed");
  }

  runSteps(engine, step, 60 * StepsPerSecond);

  if (engine.state(game::flow) != game::gameOver || players.trySingle()) {
    return fail("the enemies did not end the round within one minute");
  }

  engine.actions().buttonDown(oly::input::Key::Enter);
  runSteps(engine, step, 1);

  if (std::get<2>(players.single()).points != PlayerHealth) {
    return fail("Enter did not start a new round with full health");
  }

  const auto invariants = oly::ecs::checkInvariants(world);

  if (!invariants) {
    std::fprintf(stderr, "invariants: %s\n", invariants.error().c_str());
    return 1;
  }

  return 0;
}
```

The test is a program that returns 0 when the game behaves, and prints what failed otherwise. In order:

- It builds what `runGame` builds for the shell, without the window: a `World`, an `Engine` on it, `setUpGame`, which the build generates to declare the schema and turn on the plugins, and then our `addGameplay`.
- `world.query` gives the query of the players once; the test reads it after each stage.
- The first `engine.frame(0.0)` starts `flow` in `menu` and runs no step. Each later call passes a time one step after the last, so the engine runs exactly one fixed step ([The loop](../explanation/the-loop.md)).
- `buttonDown` and `buttonUp` press and release a key, as the window would. `Enter` for one step starts a round; `D` for one second moves the player 200 pixels to the right.
- Standing still for a minute, the player meets enough enemies to lose the round: `flow` is in `gameOver`, and the scope has destroyed the player, so `trySingle()` finds none.
- One more `Enter` starts a new round, with full health.
- `checkInvariants` checks that the World is consistent after everything the test did.

Nothing builds the file yet. We add the test to the end of `cmake/game.cmake`:

```cmake
file(GLOB gameplaySources CONFIGURE_DEPENDS native/*.cpp)

oly_add_game(<target>_test
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${gameplaySources} tests/gameplay.cpp
  DEPENDS ecs app input)
target_include_directories(<target>_test PRIVATE native)

add_test(NAME <target>.gameplay COMMAND <target>_test)
```

`<target>_test` is a second program, built from the same schema and the same `native/` files as the game, with `tests/gameplay.cpp` in place of `desktop/`. It does not depend on `native_host`, because it opens no window. `add_test` registers it with CTest under the name `<target>.gameplay`.

We run `./oly build`. We see the build finish, with the test program next to the game.

## 4. Run the tests

```sh
./oly test
```

`oly test` builds the game and runs its tests. We see two tests pass: `<target>.headless`, which the template wrote and which runs the game for 120 frames without a visible window, and `<target>.gameplay`, ours. The run ends with `100% tests passed`.

To see a failure, we change `PlayerHealth` in `native/spawning.cpp` to `4` and run `./oly test` again. We see `<target>.gameplay` fail with `Enter did not start a new round with full health`. We change it back to `3`.

## What we built

A test that drives the game the way a player would, with a clock it controls, and checks the World at each stage of a round: the start, the movement, the game over and the restart. The shell and the test add the same gameplay through one function.

- [The loop](../explanation/the-loop.md): why a frame time we choose gives the same steps on every run.
- [States and scope](../explanation/states-and-scope.md): why the player is gone after the game over.
- [Environments and hosts](../explanation/environments-and-hosts.md): what the shell adds around the engine.
