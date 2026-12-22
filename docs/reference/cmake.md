# CMake

[Reference](../README.md#reference) · Why: [Plugins](../explanation/plugins.md) · Template: [The game template](game-template.md)

The CMake functions and options a game uses. A game calls `oly_add_game` once per game target; a plugin calls `oly_add_plugin`, or `oly_add_engine_plugin` when it is a plugin of the engine. The configure messages are in [Errors](errors.md#at-build-time). The options of the engine's own build are in [Commands](contributor/commands.md#engine-options).

## `oly_add_game`

```cmake
oly_add_game(<target>
  ENVIRONMENT web|native
  DIMENSION 2d|3d
  SCHEMA <file.oly>
  SOURCES <cpp...>
  DEPENDS <modules...>
  [PLUGINS <plugins...>]
  [DEV_PLUGINS <plugins...>]
  [TYPESCRIPT <directory>])
```

Defines the executable `<target>` in `games/` of the build folder.

| Argument | Meaning |
|---|---|
| `ENVIRONMENT` | `web` or `native`. It must be the environment of the build: `web` under Emscripten, `native` otherwise |
| `DIMENSION` | `2d` or `3d`. Turns on [`essentials2d`](plugins/essentials2d.md) or [`essentials3d`](plugins/essentials3d.md); `PLUGINS` and `DEV_PLUGINS` must not list either |
| `SCHEMA` | the game's `.oly` file |
| `SOURCES` | the game's `.cpp` files |
| `DEPENDS` | the modules the game links: `ecs app capi` for a web game, `ecs app input native_host` for a desktop game |
| `PLUGINS` | the other plugins to turn on ([Plugins](plugins/README.md)) |
| `DEV_PLUGINS` | plugins for development, such as `inspector_imgui` and `profiler`. They behave as `PLUGINS`, installed after them, except in a distribution, which leaves them out |
| `TYPESCRIPT` | web games: the directory where the build writes the schema as TypeScript |

The call:

1. Puts the plugin of `DIMENSION` first, then the plugins of `PLUGINS`, then those of `DEV_PLUGINS`. With `OLY_DISTRIBUTION` on, the last ones, and the dependencies only they reach, are left out: not linked, not installed, not merged into the schema. The target always gets the definition `OLY_DEV_PLUGINS`, `1` or `0`, for the code that uses a development plugin: wrap it in `#if OLY_DEV_PLUGINS`.
2. Orders the list: each plugin after the plugins it depends on, each plugin once, and independent plugins in the order of the list. A game that lists only `inspector_imgui` also gets `inspector`, before it.
3. Runs `oly-schema` on the game's `.oly`, with the engine's `app.oly` and the `.oly` of each plugin that has one. It writes `schema.generated.hpp`, `schema_declaration.generated.cpp` (`oly::app::declareSchema`), `schema_reflection.generated.cpp` (`oly::app::reflectionTable`) and `schema_registry.generated.cpp` into `<build folder>/<target>_generated/`, which is on the include path of the target.
4. Writes `game_setup.generated.cpp`, which defines `oly::app::setUpGame(Engine&, PluginConfigs)`: it calls `declareSchema`, then installs each plugin that has a `plugin.hpp`, in the order of step 2, through `installPluginFrom`, which gives a plugin with a `Config` the one set for it in the `PluginConfigs` ([Plugins in C++](cpp/plugins.md#pluginconfigs)). It ends with `configs.checkAllTaken()`: a config set for a plugin the game does not turn on stops with `OLY_ASSERT`, in builds with asserts on.
5. Links the modules of `DEPENDS` and the plugins.
6. With `ENVIRONMENT web`: compiles the schema registry, links `oly::web_host`, and makes the target a WASM module with the suffix `.mjs`, an ES module factory that runs in Node.js and in the browser, with memory growth on. With `ENVIRONMENT native`: `SOURCES` holds `main`, which calls `oly::native_host::runGame` ([Native host](native-host.md)) or calls `setUpGame` and drives the loop itself.
7. With `TYPESCRIPT`: writes the same schema as TypeScript into the directory, one module per namespace: `app.generated.ts`, `game.generated.ts` and `<plugin>.generated.ts` for each plugin with a schema.

`oly_add_game` also writes `build_info.generated.cpp`, which defines `oly::app::buildInfo()` ([`BuildInfo`](cpp/engine-and-systems.md#buildinfo)). It is a file of its own, so a new commit of the engine does not regenerate the schema.

- **Game version.** `OLY_GAME_VERSION` in the `oly.env` of the top-level project, matching `[0-9A-Za-z][0-9A-Za-z.+-]*`. The key is optional: with no file or no key the version is empty. A line that repeats the key counts if it is the last one. Another value stops the configure with `OLY_GAME_VERSION in <file> is '<value>'`. The file is a configure dependency.
- **Engine commit.** The 40 hex digits of the commit of the engine's source folder, with `-dirty` added when a tracked file changed. It is `unknown` when git is missing, when git cannot read the folder (a checkout owned by another user in a container) and when the folder is not the root of its repository: a copy of the engine without `.git`, inside the game's repository, never reports the game's commit. CMake reads it at each configure.

`declareSchema` declares the events, actions and machines of the schema, then the reflection table. For `DIMENSION 2d` and `PLUGINS physics2d`, `game_setup.generated.cpp` is:

```cpp
// Generated by oly_add_game: do not edit.
#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/app/plugin_configs.hpp"
#include "oly/app/schema.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/physics2d/plugin.hpp"

namespace oly::app {
  void setUpGame(Engine& engine, PluginConfigs configs) {
    declareSchema(engine);
    oly::app::installPluginFrom<oly::essentials2d::Plugin>(engine, configs);
    oly::app::installPluginFrom<oly::physics2d::Plugin>(engine, configs);
    configs.checkAllTaken();
  }
}
```

How a game turns a plugin on: [Use a plugin](../how-to/use-a-plugin.md).

## `oly_game_assets`

```cmake
oly_game_assets(<target>
  DIRECTORY <folder>
  [DEPENDS <targets...>])
```

Declares the folder that goes to the `assets/` of the package of a desktop game. Call it after `oly_add_game`. `<folder>` may hold generator expressions, such as `$<TARGET_FILE_DIR:game>/assets`. The targets in `DEPENDS` fill the folder, and the package target waits for them. Without the call, the `assets/` folder at the root of the top-level project is used when it exists. A folder that was declared and does not exist stops the install with `the asset folder <folder>, declared with oly_game_assets, does not exist`.

## `oly_add_plugin` and `oly_add_engine_plugin`

```cmake
oly_add_plugin(NAME <name>
  [SCHEMA <file.oly>]
  DEPENDS <modules...>
  [PLUGINS <plugins...>])

oly_add_engine_plugin(NAME <name>
  [SCHEMA <file.oly>]
  DEPENDS <modules...>
  [PLUGINS <plugins...>])
```

`oly_add_plugin` defines a plugin of a game or of a third party. `oly_add_engine_plugin` defines a plugin of the engine or of its tests; the boundary lint rejects it outside `plugins/` and `engine/` ([Boundary rules](contributor/boundary-rules.md)).

| Argument | Meaning |
|---|---|
| `NAME` | the plugin's name: `[a-z][a-z0-9_]*`, and not `game`, `app` or `oly` |
| `SCHEMA` | the plugin's `.oly` file, relative to the directory of the `CMakeLists.txt` that calls the function |
| `DEPENDS` | the modules the plugin links |
| `PLUGINS` | the plugins it depends on. A game that turns this plugin on gets them too, installed first |

| Item | Engine plugin | Public plugin |
|---|---|---|
| target | `oly_<name>`, alias `oly::<name>` | `<name>` |
| namespace | `oly::<name>` | `<name>` |
| install class | `oly::<name>::Plugin`, in `include/oly/<name>/plugin.hpp` | `<name>::Plugin`, in `include/<name>/plugin.hpp` |
| sources | `src/*.cpp`, at least one with a `plugin.hpp`; optional without | `src/*.cpp`, optional |
| library | static; `INTERFACE` with no `src/*.cpp` | static; `INTERFACE` with no `src/*.cpp` |
| generated header, with `SCHEMA` | `oly/<name>/schema.generated.hpp` | `<name>/schema.generated.hpp` |

- A plugin with no `plugin.hpp` has no install: `setUpGame` neither includes nor installs it, and its schema still reaches the game.
- With `SCHEMA`, the `.oly` of each plugin in `PLUGINS`, and of their dependencies, reaches `oly-schema` too, so the plugin's `.oly` may name their structs and enums.
- An `INTERFACE` plugin carries its include directories and its generated header, and compiles nothing.

How to write one: [Write a plugin](../how-to/write-a-plugin.md).

## Options

A game sets these options when it configures. `oly build` and the other game tasks pass the ones they need ([The `oly` command](cli.md)).

| Option | Default | What it does |
|---|---|---|
| `OLY_BUILD_NATIVE_HOST` | `OFF` | builds `oly::native_host` and fetches SDL3. A desktop game needs it. On Emscripten it stops the configure |
| `OLY_USE_SYSTEM_SDL3` | `OFF` | builds the engine against an SDL3 `3.2` or newer that the game already has as a target, or that `find_package(SDL3)` finds, instead of the fetched one ([An installed SDL3](#an-installed-sdl3)) |
| `OLY_SDL3_LICENSE_FILE` | empty | the license of that SDL3, for the `LICENSES.txt` of a distribution, when it was installed without `share/licenses/SDL3/LICENSE.txt` |
| `OLY_BUILD_TESTS` | `ON` when the engine is the top-level project, `OFF` when a game fetches it | builds the engine's own tests |
| `OLY_ENABLE_ASSERTS` | empty | `0` or `1`. Empty is `0` for the build types `Release`, `RelWithDebInfo` and `MinSizeRel`, and `1` otherwise. With `0`, `OLY_ASSERT` checks nothing |
| `OLY_ALLOW_UNTESTED_TOOLCHAIN` | `OFF` | turns the error for an Emscripten other than `EMSDK_VERSION` of `toolchain.env` into a warning. The minimums of GCC, MinGW GCC, CMake and Ninja stay errors |
| `OLY_SCHEMA_TOOL` | `build/schema-tool/bin/oly-schema` in the engine's source folder | the `oly-schema` that `oly_add_game` and `oly_add_plugin` run when the build has no `oly-schema` target, as in a web build. It must run on the machine that builds. The configure stops when the file does not exist |

Every configure checks the toolchain against `toolchain.env`: Emscripten at exactly `EMSDK_VERSION`; GCC at `GCC_MINIMUM` or newer (`MINGW_GCC_MINIMUM` when the target is Windows); CMake at `CMAKE_MINIMUM` or newer; Ninja, when it is the generator, at `NINJA_MINIMUM` or newer. Clang is not checked.

## The prebuilt engine

`find_package(Oly CONFIG)` loads an engine compiled in `Debug` and `Release` for one platform: `linux-x64`, `windows-x64-msvcrt` or `windows-x64-ucrt`. After it a native game calls the same functions and links the same names as after a `FetchContent` of the engine's source, and compiles no engine source.

- **The build types.** `RelWithDebInfo` and `MinSizeRel` link the `Release` libraries; every other type links `Debug`. The value of `OLY_ASSERT` follows the same rule as in a source build.
- **`COMPONENTS`.** `find_package(Oly COMPONENTS render2d)` stops when the package has no plugin of that name. The package has every plugin of the engine; `oly_add_game` still turns on only the ones it lists.
- **Through `FetchContent`.** With `FIND_PACKAGE_ARGS <version> EXACT CONFIG NAMES Oly` in `FetchContent_Declare(oly ...)`, `-Doly_DIR=<package>/lib/cmake/Oly` names the package. `FETCHCONTENT_SOURCE_DIR_OLY` wins over it.
- **SDL3.** The package brings its own static SDL3. The configure stops when the game already has a target `SDL3::SDL3-static` or `SDL3::SDL3`: with `OLY_USE_SYSTEM_SDL3` the engine is built from source against it.

The package reads what the compiler of the configure predefines, and does not load when it does not fit. It prints `Oly <version>: the prebuilt package is not used: <reason>`; `FetchContent` then builds the engine from source, and a plain `find_package(Oly REQUIRED)` stops. The first reason that holds is the one printed:

| Reason | When |
|---|---|
| `a web game builds the engine from source` | the compiler is Emscripten |
| `it needs GCC's standard library (libstdc++)` | the compiler is MSVC, or uses libc++ |
| `it is built for <platform>` | another system or processor |
| `it uses the C runtime <msvcrt\|ucrt>, and this compiler the other one` | a MinGW of the other C runtime |
| `it needs GCC <n> or newer` | the libstdc++ is older than the one the package was compiled with |
| `it needs glibc <minimum> or newer, and this system has <version>` | on Linux, a glibc below `GLIBC_PACKAGE_MINIMUM` of `toolchain.env` |
| `OLY_ENABLE_ASSERTS=<value> needs the engine compiled with it` | `OLY_ENABLE_ASSERTS` is not empty |
| `OLY_USE_SYSTEM_SDL3 needs the engine compiled against that SDL3` | `OLY_USE_SYSTEM_SDL3` is on |

The compiler is not compared beyond its libstdc++, so a Clang that uses GCC's standard library fits.

## An installed SDL3

With `-DOLY_USE_SYSTEM_SDL3=ON` the engine compiles from source and links `SDL3::SDL3-static` when that target exists, else `SDL3::SDL3`. The targets are the game's own, when it defines them before the engine; otherwise they come from `find_package(SDL3 3.2 CONFIG REQUIRED)`, which reads `CMAKE_PREFIX_PATH` and `SDL3_DIR`.

In a distribution, a shared SDL3 is copied beside the executable: `libSDL3.so.0` on Linux, where the executable gets the run path `$ORIGIN`, and the `.dll` on Windows. The license comes from the installed SDL3 or from `OLY_SDL3_LICENSE_FILE`; without either the configure stops.

## OLY_DISTRIBUTION

`-DOLY_DISTRIBUTION=ON` configures a distribution: the game targets leave their `DEV_PLUGINS` out and get `OLY_DEV_PLUGINS=0`. It is off by default. The configure stops under Emscripten and when `CMAKE_BUILD_TYPE` is not `Release`. The engine's libraries get no definition and no generated code from it.

With `OLY_DISTRIBUTION` on, `oly_add_game` also gives each native game the package rules, written at the end of the game's directory so that `oly_game_assets` may come after it:

- **Link options**, on the game's target only: `-Wl,--build-id=sha1`, and `-static-libstdc++ -static-libgcc` on Linux or `-static` on Windows, so the player needs only the system's C library. The engine's libraries are the same as in any `Release` build; `oly package` adds `-g` to every target ([The `oly` command](cli.md)).
- **The target `<target>_package`**, which builds the game and the targets that fill its assets.
- **The install component `<target>_package`.** `cmake --install <build> --component <target>_package --prefix <stage>` writes `<stage>/package/`, with the executable, `assets/` and `LICENSES.txt`, and `<stage>/symbols/<build id>/<executable>.debug`.

The executable in `package/` is stripped. Its debug information is in the symbols file, and both hold the same build id: the GNU build id on Linux, the signature of the `RSDS` entry on Windows. The install stops, naming the variable, when the executable has no build id or when `CMAKE_OBJCOPY`, `CMAKE_STRIP` or `CMAKE_OBJDUMP` is not set.

`LICENSES.txt` holds the license of the engine, of SDL3, of the compiler's runtime (the GCC Runtime Library Exception; the mingw-w64 license too on Windows) and of each plugin that ships and recorded one with the global property `OLY_PLUGIN_LICENSE_<name>`: a game that ships `inspector_imgui` gets Dear ImGui's.
