# Use a plugin

[Docs](../README.md#how-to-guides)

Turn on a plugin that already exists, such as `physics2d`, `camera2d` or one of your own, and use what it adds. It assumes a game made by `oly new` ([The game template](../reference/game-template.md)); the plugins of the engine are listed in [Plugins](../reference/plugins/README.md).

## 1. List the plugin

Add the plugin to `PLUGINS` of `oly_add_game` in `cmake/game.cmake`:

```cmake
oly_add_game(<target>
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${gameSources}
  DEPENDS ecs app input native_host
  PLUGINS physics2d camera2d)
```

`DIMENSION` already turns on `essentials2d` or `essentials3d`: do not list them in `PLUGINS`. A plugin that needs another one turns it on too, and installs after it.

## 2. Build

```sh
./oly build
```

The build merges the plugin's types into the game's schema, so `schema.generated.hpp` declares them in the plugin's namespace (`oly::physics2d::Body`), and the generated `setUpGame` installs the plugin. Nothing else in the game's code changes.

## 3. Use it through data

Add the plugin's components to your entities, and its systems act on them:

```cpp
engine.world().spawn(game::Enemy{}, oly::essentials2d::Position{0.0f, 0.0f}, oly::physics2d::Body{40.0f, 0.0f});
```

A plugin's resource is a `Res` parameter like any other (`oly::app::Res<oly::camera2d::Camera>`). To reach the plugin object itself, for example to call its methods, use `engine.plugin<P>()`:

```cpp
oly::inspector::Plugin& inspector = engine.plugin<oly::inspector::Plugin>();
```

A plugin's phase is a type of its header, in `oly/physics2d/plugin.hpp`, so a phase of the game, an empty `struct Steering {};`, orders itself against it: `engine.addPhase<Steering>(oly::app::FixedStep{}).after<oly::app::Update>().before<oly::physics2d::Physics>()`.

## In TypeScript

A web game also imports the plugin's generated module and passes its namespace to the runtime. In `web/src/game.ts`:

```ts
import physics2d from "../schema/physics2d.generated.js";

super({ canvas: "game", module: "./<target>.mjs", namespaces: [essentials2d, physics2d, game], width: Width, height: Height });
```

Tests that call `loadRuntime` pass the same list.

## See also

- [Plugins](../reference/plugins/README.md): every plugin, what it adds and how to turn it on.
- [CMake](../reference/cmake.md): `oly_add_game` and `PLUGINS`.
- [Plugins in C++](../reference/cpp/plugins.md): `plugin<P>()`.
- [Plugins](../explanation/plugins.md): when a plugin installs and who owns it.
- [Write a plugin](write-a-plugin.md).
