# Oly

Oly is a game engine in C++20 for 2D games, built on an archetype ECS (*Entity Component System*). A game runs in the browser (WebAssembly with a TypeScript client) or on the desktop (a native host in a window). Oly is a production engine for indie 2D games; 3D is expected later. C++ on `native` is the first-class environment, and `web` stays supported and may lag one phase behind. Every performance target has a benchmark and a recorded result ([Benchmark results](docs/reference/benchmarks/README.md)).

> **Status:** version `0.x`, in development. The API may change. The packages are not published on npm: a release carries them.

## Features

With Oly you can:

- keep thousands of entities in an archetype ECS and iterate over them without copies;
- run systems on a thread pool, ordered by the components and resources each one declares;
- write gameplay in **C++**, and in **TypeScript** on the web, or mix both in the same phase;
- run a **fixed-step loop** with pause, hidden-window handling and render interpolation;
- send **events** between systems, in batches;
- map the keyboard and mouse to **actions** and rebind them at run time;
- **schedule** work on the game clock that pauses with the game;
- organize the game in **states** (menu, playing, game over) that clean up after themselves;
- **save** a game to bytes and restore it, and inspect the world while it runs;
- **test the game** with a fake clock and fake input, in Node or in a native test.

Oly does not draw or play audio, and its physics does not collide yet: the game does ([Known limitations](docs/reference/limits.md)).

## Install

| | Linux | Windows |
|---|---|---|
| Shell | any POSIX shell | Git Bash |
| Tools | `curl`, `tar` | `curl`, `tar` (Git Bash has them) |
| `native` game | `cmake`, `git`, `make` and GCC | MSYS2 UCRT64 with GCC, CMake and Ninja |
| `web` game | the same, plus Node.js and emsdk | the same, plus Node.js and emsdk |

A `native` game downloads the engine compiled. To compile it from source on Linux, install the X11 and Wayland development headers that SDL3 needs too.

`oly doctor` checks `cmake`, `ninja` (Windows only) and, for a `native` game, `g++` or, for a `web` game, `emcc`, `node` and `npm`, and says what is missing. It does not check `curl`, `tar`, `git`, `make` or the X11 and Wayland headers. The versions and the full table are in [The `oly` command](docs/reference/cli.md#host-requirements).

## Create a game

Install `oly` once. It is one file in a folder on the `PATH`, here `~/.local/bin`; on Git Bash, use `~/bin`:

```sh
mkdir -p ~/.local/bin
curl -fsSL https://github.com/esliph/oly/releases/latest/download/oly -o ~/.local/bin/oly && chmod +x ~/.local/bin/oly
command -v oly
```

When `command -v oly` prints nothing, add `export PATH="$HOME/.local/bin:$PATH"` to `~/.bashrc` and open a new shell.

Then create a game and run it:

```sh
oly doctor --environment web                # or: --environment native
oly new my-game --environment web
cd my-game
./oly test
./oly run
```

With nothing installed, download `oly` into the folder of the game:

```sh
mkdir my-game && cd my-game
curl -fsSLO https://github.com/esliph/oly/releases/latest/download/oly
sh oly new . --environment web
```

Either way, the game holds its own launcher as `./oly`. The details are in [The `oly` command](docs/reference/cli.md#the-launcher).

## Minimal example

The `<game>.oly` file declares the `Player` tag and the `move` action. The C++ system moves every `Player` by the axis of `move`:

<!-- template: templates/game/common/game.oly -->
```
tag Player
action move: axis2d
```

<!-- template: templates/game/common/native/movement.cpp -->
```cpp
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
    position.x += axis.x * distance;
    position.y += axis.y * distance;
  });
}

OLY_SYSTEM(movePlayer);
```

`oly new` writes these files at `<game>/<game>.oly` and `<game>/native/movement.cpp`. A web game runs the same C++ system in WebAssembly and draws in TypeScript: [Take the game to the web](docs/tutorials/web.md).

## Documentation

| Where | What it has |
|---|---|
| [Tutorials](docs/README.md#tutorials) | build a small arena game in C++ on the desktop, part by part, then take it to the web |
| [How-to guides](docs/README.md#how-to-guides) | steps for one task: a gameplay pattern, a test, a plugin, a save, an upgrade |
| [Reference](docs/README.md#reference) | the behaviour a game relies on, the C++ and TypeScript APIs, the plugins, the `oly` command, errors, limits and benchmarks |
| [Explanation](docs/README.md#explanation) | why the engine works the way it does, and what it costs |
| [Working on the engine](docs/README.md#working-on-the-engine) | toolchain, commands, repository map and release |

## Contributing

Bug fixes, tests, benchmarks and documentation are welcome as pull requests against `develop`; a new feature or a public API change starts with an issue. Read [CONTRIBUTING.md](CONTRIBUTING.md) and the [code of conduct](CODE_OF_CONDUCT.md). Questions are welcome in an issue: [SUPPORT.md](SUPPORT.md). Security problems are reported privately: [SECURITY.md](SECURITY.md).

## License

[MIT](LICENSE).
