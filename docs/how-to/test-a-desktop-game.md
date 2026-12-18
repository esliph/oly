# Test a desktop game

[Docs](../README.md#how-to-guides)

Check that a desktop game starts, runs and exits with no display, and check what its gameplay did. It assumes a game made by `oly new <game> --environment native` ([The game template](../reference/game-template.md)): the gameplay is in `native/`, the SDL code in `desktop/`, and `<target>` is the game's name with `-` replaced by `_`.

## 1. Run the whole game with no display

The template already registers a test that runs the game for 120 frames with SDL's dummy video driver: `<target>.headless` in `cmake/game.cmake`. With `--frames`, each frame advances the clock by one fixed step, so the run covers a known game time. To run it by hand:

```sh
SDL_VIDEO_DRIVER=dummy ./oly run --frames 120
```

This checks that the game starts, runs and exits cleanly.

## 2. Check what the gameplay did

Run the gameplay with no window: build an `Engine`, drive `frame` with a time you choose, then read the `World`. This test holds `D` for one second and checks that the player moved right. Put it in `test/main.cpp`:

```cpp
#include <cstdio>
#include <string>

#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/ecs/world.hpp"
#include "schema.generated.hpp"
#include "systems.hpp"

int main() {
  oly::ecs::World world;
  oly::app::Engine engine(world);
  oly::app::setUpGame(engine);

  engine.actions().bind(game::move, {oly::input::Key::W, oly::input::Key::S, oly::input::Key::A, oly::input::Key::D});
  engine.addSystem<&movePlayer>(oly::app::Update{}, "movePlayer");
  const oly::ecs::Entity player = world.spawn(game::Player{}, oly::essentials2d::Position{0.0f, 0.0f});

  engine.actions().buttonDown(oly::input::Key::D);
  engine.frame(0.0);

  for (int step = 1; step <= 60; ++step) {
    engine.frame(step / 60.0);

    const auto invariants = oly::ecs::checkInvariants(world);

    if (!invariants) {
      std::fprintf(stderr, "step %d: %s\n", step, invariants.error().c_str());
      return 1;
    }
  }

  if (world.get<oly::essentials2d::Position>(player).x <= 0.0f) {
    std::fprintf(stderr, "the player did not move right\n");
    return 1;
  }

  return 0;
}
```

The first `frame` only records the time; each later call that advances by `1 / 60` runs one fixed step at the default 60 Hz.

## 3. Register the test

The test needs the generated schema but no window. In `cmake/game.cmake`, after the game, build it with `oly_add_game` too, without `native_host`, and register it with ctest:

```cmake
oly_add_game(<target>_test
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES native/movement.cpp test/main.cpp
  DEPENDS ecs app input)
target_include_directories(<target>_test PRIVATE native)

add_test(NAME <target>.gameplay COMMAND <target>_test)
```

When the game lists `PLUGINS`, list the same ones here, so this `setUpGame` installs them too.

## 4. Run the tests

```sh
./oly test
```

`oly test` builds the game and runs every ctest test. To run only some of them on the build it left:

```sh
ctest --test-dir build/cmake -R '^<target>\.'
```

## See also

- [Drive the loop yourself](drive-the-loop-yourself.md): `frame` and input from a test.
- [Debug the world](debug-the-world.md): `checkInvariants` and the shape of the world.
- [Native host](../reference/native-host.md): `runGame`, `--frames` and `RunOptions`.
- [Loop](../reference/contract/loop.md): the first frame and the fixed step.
- [Test a web game](web/test-a-web-game.md).
