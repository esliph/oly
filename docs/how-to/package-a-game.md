# Package a game

[Docs](../README.md#how-to-guides)

Turn a desktop game into a folder, a `.zip` and a symbols folder that a player runs without Oly, MinGW or a console, and read the crash log a player sends back. It assumes a game made by `oly new <game> --environment native` ([The game template](../reference/game-template.md)). The commands are in [The `oly` command](../reference/cli.md); the CMake side is in [CMake](../reference/cmake.md).

## 1. Give the game a version

`oly package` names its files after `OLY_GAME_VERSION` in `oly.env`. A new game has `OLY_GAME_VERSION=0.1.0`. A game made before that key existed adds the line; only `oly package` needs it.

```text
OLY_GAME_VERSION=1.0.0
```

The version may use letters, digits, `.`, `+` and `-`. The game reads it back with `oly::app::buildInfo().version`, and the crash log carries it.

## 2. Leave the development plugins out

The inspector and the profiler are for you, not for the player. List them in `DEV_PLUGINS` instead of `PLUGINS`:

```cmake
oly_add_game(my_game
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/my-game.oly
  SOURCES ${gameSources}
  DEPENDS ecs app input native_host
  PLUGINS sdl_renderer
  DEV_PLUGINS profiler)
```

In a build that is not a distribution they work as if they were in `PLUGINS`. In a package they are not installed, linked or merged into the schema, and the game's target gets `OLY_DEV_PLUGINS=0`. Code that names one goes inside `#if OLY_DEV_PLUGINS`, includes and `Config` included:

```cpp
#if OLY_DEV_PLUGINS
#include "oly/profiler/plugin.hpp"
#endif
```

A plugin in both lists stops the configure, and so does a `PLUGINS` entry that depends on a `DEV_PLUGINS` entry: it would bring the development plugin into the package ([Use a plugin](use-a-plugin.md)).

## 3. Say where the assets are

With nothing declared, the `assets/` folder at the root of the game goes to `assets/` in the package. When the build writes the assets, or they are elsewhere, declare the folder and the targets that fill it, after `oly_add_game`:

```cmake
oly_game_assets(my_game
  DIRECTORY $<TARGET_FILE_DIR:my_game>/assets
  DEPENDS my_game_assets)
```

A folder that was declared and does not exist stops the install. At run time the game reads `assets/` beside its executable, from any working folder ([Load assets](load-assets.md)).

## 4. Package

```sh
./oly package                    # linux-x64 on Linux, windows-x64 on Windows
./oly package --platform windows # a Windows package from Linux, with MinGW
```

`oly package` builds a `Release` with debug information, runs no test and writes, in `dist/`:

```text
dist/
  my_game-1.0.0-linux-x64/            the executable, assets/ and LICENSES.txt
  my_game-1.0.0-linux-x64.zip         the same folder, zipped
  my_game-1.0.0-linux-x64-symbols/
    <build id>/my_game.debug          the debug information of this build
```

Give the player the `.zip`. Keep the symbols folder: it is the only way to read a crash log of this build, and packaging the same version again adds a folder next to it instead of replacing it.

## 5. Test the package

Run it the way a player does, not from the build folder: extract the zip somewhere else and start the game from another working folder.

```sh
cd "$(mktemp -d)" && unzip /path/to/dist/my_game-1.0.0-linux-x64.zip
cd / && SDL_VIDEO_DRIVER=dummy "<folder>/my_game-1.0.0-linux-x64/my_game" --frames 120
```

The Linux package needs the system's C library and nothing else; its minimum version is in [Limits](../reference/limits.md#platforms-and-builds). A Windows package opens no console: an exception that escapes opens a message box instead.

## 6. Read a crash log

A game that crashes writes `crash-<date and time>.log` beside its executable, or in the player's data folder when that folder cannot be written ([The crash log](../reference/native-host.md#the-crash-log)). Ask the player for the file, then:

```sh
./oly symbolize crash-20261217-140534.log
```

Each frame of the game gets its function, file and line. The command finds the symbols in `dist/` by the build id in the log, and refuses when it has none, since a wrong line is worse than none. If the symbols are in another folder, pass it with `--symbols <folder>`. What the log does not catch is in [Limits](../reference/limits.md#the-crash-log).

## See also

- [The `oly` command](../reference/cli.md#oly-package): `oly package` and `oly symbolize`.
- [CMake](../reference/cmake.md#oly_game_assets): `DEV_PLUGINS`, `OLY_DISTRIBUTION`, `oly_game_assets`.
- [Native host](../reference/native-host.md#a-distribution): what a distribution changes at run time.
- [Errors](../reference/errors.md): the messages of the package and the symbols.
