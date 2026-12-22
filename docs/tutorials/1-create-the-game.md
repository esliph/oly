# 1. Create the game

[Tutorial](README.md) · Next: [2. Add enemies](2-add-enemies.md)

## What we will build

A game in its own folder, made from the engine's template: a window with a white square that we move with `W`, `A`, `S` and `D`. Then we read the three files that make it: the schema, the system and the shell. Every later part changes these files.

## Before you start

We need these tools. Step 1 checks the compiler and CMake for us.

- On Linux: `curl`, `tar`, `git`, `make`, CMake, GCC, and the X11 and Wayland development headers that SDL3 needs to open a window.
- On Windows: Git Bash, and MSYS2 UCRT64 with `gcc`, `cmake` and `ninja`, its `bin` folder on the `PATH` of Git Bash. We run every command of the series from Git Bash.

The versions are in [The `oly` command](../reference/cli.md).

## 1. Install `oly` and check the tools

`oly` is one file. We download it into a folder on the `PATH`:

```sh
mkdir -p ~/.local/bin
curl -fsSL https://github.com/esliph/oly/releases/latest/download/oly -o ~/.local/bin/oly && chmod +x ~/.local/bin/oly
```

On Git Bash that folder is `~/bin`:

```sh
mkdir -p ~/bin
curl -fsSL https://github.com/esliph/oly/releases/latest/download/oly -o ~/bin/oly && chmod +x ~/bin/oly
```

`command -v oly` prints the path of the file. When it prints nothing on Linux, we add this line to `~/.bashrc` and open a new shell:

```sh
export PATH="$HOME/.local/bin:$PATH"
```

Then we check the tools:

```sh
oly doctor --environment native
```

`oly doctor` compares our tools with the versions the engine needs.

We see one line per tool. A line that starts with `ok` is ready. A line that starts with `old`, `missing` or `wrong` names what to install; we install it and run the command again, until every line starts with `ok`.

## 2. Create the game

```sh
oly new <game> --environment native
cd <game>
```

`<game>` is the name of our game and of its folder: lowercase letters, digits and `-`, starting with a letter. The series writes it as `<game>`; we type our own name.

We see `created <game> (native, oly <version>)`. The folder holds `oly`, `oly.env`, `<game>.oly`, `CMakeLists.txt`, `cmake/game.cmake`, `native/` and `desktop/`. `./oly` is the launcher of this game: from now on, every command runs through it.

With nothing installed, the same game comes from an `oly` downloaded into its folder:

```sh
mkdir <game> && cd <game>
curl -fsSLO https://github.com/esliph/oly/releases/latest/download/oly
sh oly new . --environment native
```

## 3. Run the game

```sh
./oly run
```

`oly run` builds the game and starts it. The first build downloads the engine and SDL, so it takes a few minutes; the next ones take seconds.

We see a window with a white square in the middle. We press `W`, `A`, `S` and `D`, and the square moves. We close the window to stop the game.

## 4. Read the schema

The schema declares the data of the game. This is `<game>.oly`:

```
tag Player
action move: axis2d
```

`Player` is a tag: a component with no fields, which marks the entity we move. `move` is an input action with two axes, which the game reads instead of the keys ([Input](../explanation/input.md)).

The schema does not declare a position. `cmake/game.cmake` names `DIMENSION 2d`, which turns on the `essentials2d` plugin, and the plugin declares `Position` ([Plugins](../explanation/plugins.md)).

The build turns the schema into C++ ([Schema](../explanation/schema.md)). We open `build/cmake/<target>_generated/schema.generated.hpp`, where `<target>` is our game name with each `-` written as `_`. We see `struct Player {};` inside `namespace game`, and the handle `game::move`.

## 5. Read the system

The gameplay lives in `native/`. This is `native/movement.cpp`:

```cpp
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "systems.hpp"

namespace {
  // Pixels per second; an initial value, not measured.
  constexpr float PlayerSpeed = 200.0f;
}

void movePlayer(oly::app::Query<oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Res<const oly::input::ActionMap> actions, const oly::app::StepInfo& step) {
  const oly::input::Vector2 axis = actions->axis2d(game::move);
  const float distance = PlayerSpeed * step.fixedDeltaTime;

  players.each([&](oly::essentials2d::Position& position) {
    position.x += axis.x * distance;
    position.y += axis.y * distance;
  });
}

OLY_SYSTEM(movePlayer);
```

`movePlayer` is a system: a function the engine runs once per fixed step, 60 times per second ([The loop](../explanation/the-loop.md)). Its parameters say what it touches, and the engine fills them in:

- `Query<oly::essentials2d::Position, oly::ecs::With<game::Player>>` visits every entity that has a `Position` and the tag `Player`, and lets the system write the `Position` ([The ECS model](../explanation/ecs-model.md)).
- `Res<const oly::input::ActionMap>` reads the input actions.
- `const oly::app::StepInfo&` gives the length of the step, `fixedDeltaTime`, in seconds.

`OLY_SYSTEM(movePlayer);` registers the function by its name. `native/systems.hpp` declares it, so the shell can add it:

```cpp
#pragma once

#include "oly/app/system_parameters.hpp"
#include "oly/ecs/query.hpp"
#include "oly/input/action_map.hpp"
#include "schema.generated.hpp"

// Registered by name through OLY_SYSTEM; declared here for a shell that adds it with Engine::addSystem.
void movePlayer(oly::app::Query<oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Res<const oly::input::ActionMap> actions, const oly::app::StepInfo& step);
```

We see the speed in the window: from the middle, with `D` held, the square reaches the right edge in about a second and a half.

## 6. Read the shell

The engine does not draw. The shell, `desktop/main.cpp`, owns the window and draws with SDL ([Environments and hosts](../explanation/environments-and-hosts.md)). This is the whole file:

```cpp
#include <SDL3/SDL.h>

#include <vector>

#include "oly/app/engine.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/ecs/query.hpp"
#include "oly/ecs/world.hpp"
#include "oly/native_host/game.hpp"
#include "oly/sdl_renderer/device.hpp"
#include "schema.generated.hpp"
#include "systems.hpp"

namespace {
  constexpr int LogicalWidth = 640;
  constexpr int LogicalHeight = 360;
  constexpr float PlayerSize = 16.0f;

  // What the draw reads: filled in Extract, where a system may read the World, and read in Render, where it may not.
  struct PlayerSnapshot {
    std::vector<oly::essentials2d::Position> positions;
  };

  void extractPlayers(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::ExtractInto<PlayerSnapshot> snapshot) {
    snapshot->positions.clear();

    players.each([&](const oly::essentials2d::Position& position) { snapshot->positions.push_back(position); });
  }

  void draw(oly::app::Extracted<PlayerSnapshot> snapshot, oly::app::FrameRes<oly::sdl_renderer::Device> device) {
    SDL_Renderer* renderer = device->renderer();

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);

    for (const oly::essentials2d::Position& position : snapshot->positions) {
      const SDL_FRect box{position.x - PlayerSize / 2, position.y - PlayerSize / 2, PlayerSize, PlayerSize};
      SDL_RenderFillRect(renderer, &box);
    }
  }

  class MyGame : public oly::native_host::Game {
   public:
    MyGame()
      : Game({"<game>", LogicalWidth, LogicalHeight}) {}

    void onStart(oly::app::Engine& engine, oly::native_host::Window& window) override {
      engine.actions().bind(game::move, {oly::input::Key::W, oly::input::Key::S, oly::input::Key::A, oly::input::Key::D});
      engine.addSnapshot<PlayerSnapshot>();
      engine.addSystem<&movePlayer>(oly::app::Update{}, "movePlayer");
      engine.addSystem<&extractPlayers>(oly::app::Extract{}, "extractPlayers");
      engine.addSystem<&draw>(oly::app::Render{}, "draw");

      engine.world().spawn(game::Player{}, oly::essentials2d::Position{LogicalWidth / 2.0f, LogicalHeight / 2.0f});
    }
  };
}

int main(int argumentCount, char** arguments) {
  return oly::native_host::runGame<MyGame>(argumentCount, arguments);
}
```

In the file, in order:

- `PlayerSnapshot` is a snapshot: what the drawing needs, copied out of the World. Here it is the position of each player.
- `extractPlayers` is a second system. It reads the positions of the players, with `const`, and copies them into the snapshot, which it takes as `ExtractInto<PlayerSnapshot>`. It clears the list first, because the snapshot still holds the positions of an earlier frame.
- `draw` is a third system. It reads the copy, as `Extracted<PlayerSnapshot>`, and fills one white square per position. It cannot take a `Query`: a system of the `Render` phase reads snapshots, not the World ([A render phase](../reference/cpp/engine-and-systems.md#a-render-phase)).
- `draw` also takes `FrameRes<oly::sdl_renderer::Device>`, the GPU device the `sdl_renderer` plugin provides. `renderer()` returns the SDL renderer to draw on. The template already declares the plugin in `cmake/game.cmake`.
- `MyGame` is our game. Its constructor gives the window title and the logical size, 640 by 360 pixels: the game draws in that area, and the window scales it.
- `onStart` runs once, before the first frame. It binds `W`, `S`, `A` and `D` to the up, down, left and right of `move`, and creates the snapshot with `addSnapshot`. It adds `movePlayer` to the `Update` phase, `extractPlayers` to the `Extract` phase, which runs after the steps of a frame, and `draw` to the `Render` phase, which runs after `Extract`. Then it spawns the player: an entity with the tag `Player` and a `Position` in the middle of the arena.
- `main` hands `MyGame` to `runGame`, which opens the window and runs the loop until we close it.

We run `./oly run` again and resize the window. We see the square and the arena grow with the window, and black bars fill the sides when its shape differs from 640 by 360.

## What we built

A game in its own folder, built and run by `./oly`. Its data is declared in the schema, its gameplay is a system in `native/` that reads an action and writes positions, and its shell in `desktop/` opens the window, copies the positions into a snapshot, draws from it and spawns the player.

- [Environments and hosts](../explanation/environments-and-hosts.md): why the shell draws and the engine does not.
- [Schema](../explanation/schema.md): why the data is declared once, in the `.oly`.
- [The ECS model](../explanation/ecs-model.md): entities, components and queries.
- [The loop](../explanation/the-loop.md): the fixed step and the phases.
- [Input](../explanation/input.md): why the game reads actions instead of keys.
