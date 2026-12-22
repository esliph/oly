# The game template

[Reference](../README.md#reference) · Why: [Environments and hosts](../explanation/environments-and-hosts.md)

`oly new <directory> --environment web|native` creates a game in `<directory>` from `templates/game/` of the engine release ([`oly new`](cli.md#oly-new)). It copies `common/`, then the overlay of the environment (`web/` or `native/`) over it, and renames `gitignore` to `.gitignore`, `gitattributes` to `.gitattributes` and `game.oly` to `<game>.oly`. It replaces the placeholders in every copied file, then copies the launcher of the version as `./oly`, mode 755 ([The `oly` command](cli.md)).

## Placeholders

| Placeholder | Becomes |
|---|---|
| `@GAME_NAME@` | the game name, as typed: `[a-z][a-z0-9-]*` |
| `@GAME_TARGET@` | the game name with each `-` written as `_`: the CMake target and, on the web, the name of the `.mjs` |
| `@OLY_VERSION@` | the engine version |
| `@OLY_ENVIRONMENT@` | `web` or `native` |
| `@OLY_RELEASE_URL@` | the release URL the `@oly` npm tarballs come from |

The docs write `@GAME_NAME@` as `<game>` and `@GAME_TARGET@` as `<target>`.

## Common files

Both environments get these files.

| Template file | In `<game>/` | What it holds |
|---|---|---|
| `common/oly.env` | `oly.env` | the keys of [`oly.env`](#olyenv); `OLY_RUNNER=host` |
| `common/CMakeLists.txt` | `CMakeLists.txt` | reads `OLY_VERSION` from `oly.env` (configure stops with `oly.env has no OLY_VERSION` without it), declares the engine at the tag `v<version>` with `FetchContent`, whose `FIND_PACKAGE_ARGS` lets the prebuilt engine of that version take its place ([The prebuilt engine](cmake.md#the-prebuilt-engine)), and includes `cmake/game.cmake` |
| `common/game.oly` | `<game>.oly` | the schema: `tag Player` and `action move: axis2d` |
| `common/gitignore` | `.gitignore` | `build/`, `dist/`, `node_modules/`, `web/dist/`, `web/schema/` and `*.tsbuildinfo` |
| `common/gitattributes` | `.gitattributes` | `oly text eol=lf` |
| `common/native/movement.cpp` | `native/movement.cpp` | the system `movePlayer`, registered with `OLY_SYSTEM(movePlayer);`: moves every `game::Player` by the `game::move` action at 200 pixels per second |
| `common/native/systems.hpp` | `native/systems.hpp` | the declaration of `movePlayer`, for a shell that adds it with `Engine::addSystem` |
| `common/.github/workflows/ci.yml` | `.github/workflows/ci.yml` | on every push and pull request, runs `sh ./oly test --docker` on `ubuntu-latest` |
| not in the template | `oly` | the launcher of the version |

The signature of `movePlayer`:

```cpp
void movePlayer(oly::app::Query<oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Res<const oly::input::ActionMap> actions, const oly::app::StepInfo& step);
```

`oly::essentials2d::Position` comes from the `essentials2d` plugin, which `DIMENSION 2d` turns on ([essentials2d](plugins/essentials2d.md)).

### `oly.env`

`oly.env` names the engine version. Each line is `KEY=value`; when a key appears twice, the last line counts.

| Key | Meaning |
|---|---|
| `OLY_VERSION` | the engine release the game builds with; `oly upgrade` changes it ([`oly upgrade`](cli.md#oly-upgrade)) |
| `OLY_ENVIRONMENT` | `web` or `native` |
| `OLY_GAME` | the CMake target |
| `OLY_GAME_VERSION` | the game's own version, in the name of the package of `oly package` and in `buildInfo().version`. `0.1.0` in a new game. It may use a letter, a digit, `.`, `+` and `-` |
| `OLY_RUNNER` | `host` or `docker`: where `oly build`, `oly test` and `oly run` run ([Docker](cli.md#docker)). Default: `host` |

A web game names the version a second time, in the `@oly/core` and `@oly/web-host` URLs of `package.json`. `oly build` stops when the two differ.

## Web

The overlay `web/` runs the game as WASM with a TypeScript client.

| Template file | In `<game>/` | What it holds |
|---|---|---|
| `web/cmake/game.cmake` | `cmake/game.cmake` | `oly_add_game` for the web, and the CTest test `<target>.smoke` |
| `web/package.json` | `package.json` | the `@oly/core` and `@oly/web-host` tarballs of the engine version; `esbuild`, `typescript` and `@types/node` as dev dependencies |
| `web/tsconfig.json` | `tsconfig.json` | references the three TypeScript projects below |
| `web/web/tsconfig.json` | `web/tsconfig.json` | `web/schema/` and `web/src/` without `main.ts` and `game.ts`, with no DOM types |
| `web/web/tsconfig.browser.json` | `web/tsconfig.browser.json` | `web/src/main.ts` and `web/src/game.ts`, with the DOM types |
| `web/web/tests/tsconfig.json` | `web/tests/tsconfig.json` | the tests, with the Node.js types; emits to `web/dist/tests/` |
| `web/web/src/gameplay.ts` | `web/src/gameplay.ts` | `startGameplay(engine, drawer)`: binds `move` to `KeyW`, `KeyS`, `KeyA` and `KeyD`, spawns the player at (320, 180), adds `movePlayer` with `addNativeSystem` and a `draw` system in `Extract` |
| `web/web/src/game.ts` | `web/src/game.ts` | `MyGame`, which derives `Game` with a 640 × 360 canvas `game`, the module `./<target>.mjs` and the namespaces `essentials2d` and `game`; its `onStart` passes `startGameplay` a `Drawer` over the canvas's 2D context |
| `web/web/src/main.ts` | `web/src/main.ts` | `void runGame(new MyGame());` |
| `web/web/index.html` | `web/index.html` | the page, with `<canvas id="game">` and `./main.js` |
| `web/web/tests/smoke.test.ts` | `web/tests/smoke.test.ts` | holds `KeyD` for one second of steps and checks that the player moved 200 to the right and drew one square |

The build writes `web/schema/`, one `<namespace>.generated.ts` for the game, for `app` and for each plugin with a schema. `oly new` runs `npm install` in a web game.

### `cmake/game.cmake` of a web game

```cmake
file(GLOB nativeSources CONFIGURE_DEPENDS native/*.cpp)

oly_add_game(<target>
  ENVIRONMENT web
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${nativeSources}
  DEPENDS ecs app capi
  TYPESCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/web/schema)

add_test(NAME <target>.smoke COMMAND ${OLY_NODE} --test ${CMAKE_CURRENT_SOURCE_DIR}/web/dist/tests/)
set_tests_properties(<target>.smoke PROPERTIES ENVIRONMENT OLY_GAME_MODULE=$<TARGET_FILE:<target>>)
```

`nativeSources` holds every `.cpp` in `native/`. The test runs the compiled tests of `web/dist/tests/` with Node.js, with `OLY_GAME_MODULE` set to the path of the `.mjs`. The arguments of `oly_add_game`: [CMake](cmake.md#oly_add_game).

## Native

The overlay `native/` runs the game in a desktop window, in C++ only.

| Template file | In `<game>/` | What it holds |
|---|---|---|
| `native/cmake/game.cmake` | `cmake/game.cmake` | `oly_add_game` for the desktop, and the CTest test `<target>.headless` |
| `native/desktop/main.cpp` | `desktop/main.cpp` | `MyGame`, which derives `oly::native_host::Game` with a 640 × 360 window; its `onStart` binds `move` to `W`, `S`, `A` and `D`, adds the `PlayerSnapshot`, `movePlayer` in `Update`, `extractPlayers` in `Extract` and a `draw` system in `Render` that reads the snapshot and draws on the `sdl_renderer::Device`, and spawns the player at the center. `main` returns `oly::native_host::runGame<MyGame>(argumentCount, arguments)` |

A desktop game has no TypeScript and no `.mjs`: the target is an executable in `<build folder>/games/` ([The `oly` command](cli.md#oly-build-oly-test-and-oly-run)).

### `cmake/game.cmake` of a desktop game

```cmake
file(GLOB gameSources CONFIGURE_DEPENDS native/*.cpp desktop/*.cpp)

oly_add_game(<target>
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${gameSources}
  DEPENDS ecs app input native_host
  PLUGINS sdl_renderer)
target_include_directories(<target> PRIVATE native)

add_test(NAME <target>.headless COMMAND <target> --frames 120)
set_tests_properties(<target>.headless PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)
```

`gameSources` holds every `.cpp` in `native/` and `desktop/`. `target_include_directories` lets `desktop/main.cpp` include `systems.hpp`. The test runs the game for 120 frames with SDL's `dummy` video driver, with no display ([Native host](native-host.md)).

## See also

- [The `oly` command](cli.md): `oly new` and the other commands.
- [Native host](native-host.md): `Game`, `runGame` and the window of `desktop/main.cpp`.
- [CMake](cmake.md): `oly_add_game`.
