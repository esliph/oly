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

## 4. Set its options

A plugin that takes options has a `Config`, read once when the plugin is installed, and may have a `Settings`, which the plugin applies while the game runs. The plugin's page in [Plugins](../reference/plugins/README.md) lists them and says on which side of the frame it applies its `Settings`.

To set a `Config`, override `configurePlugins` in the `Game`. It runs before `setUpGame` installs the plugins, and a plugin you do not set gets its defaults:

```cpp
void configurePlugins(oly::app::PluginConfigs& configs) override {
  configs.set<oly::profiler::Plugin>({.frames = 1200});
}
```

A plugin you list in `DEV_PLUGINS` is not in a distribution ([CMake](../reference/cmake.md#oly_add_game)): a `configurePlugins` that sets the `Config` of one goes inside `#if OLY_DEV_PLUGINS`, because outside it the distribution does not compile, since the plugin's headers are not linked:

```cpp
void configurePlugins(oly::app::PluginConfigs& configs) override {
#if OLY_DEV_PLUGINS
  configs.set<oly::profiler::Plugin>({.frames = 1200});
#endif
}
```

A game that drives the loop itself builds a `PluginConfigs` and passes it to `setUpGame(engine, std::move(configs))` ([Drive the loop yourself](drive-the-loop-yourself.md)). A config set for a plugin the game does not turn on stops `setUpGame` with `OLY_ASSERT`, in builds with asserts on. A game fixes its own defaults in these values, in C++: options never go in the `.oly`.

To change a `Settings` while the game runs, as an options menu does, write it on the side where the plugin applies it:

- A render system takes `oly::app::FrameRes<example::Settings>` for a frame-side `Settings`, which an ImGui menu can write. Between frames, `engine.frameResource<example::Settings>()` is the same object.
- A system of `Update` takes `oly::app::Res<example::Settings>` for a simulation-side `Settings`. Between frames, `world.resource<example::Settings>()`.

A frame-side system cannot change a simulation-side `Settings`, and a step system cannot change a frame-side one. The plugin applies the change at the point its page documents, usually the next frame or the next step.

Vsync is an option of the engine, not of a renderer: write `oly::app::DisplaySettings::vsync` through `FrameRes<oly::app::DisplaySettings>`, or set `EngineConfig::display` to start with it off. A change written by an extraction system reaches the `GpuDevice` in the same frame, and one written by a render system or between frames at the start of the next frame ([`DisplaySettings`](../reference/cpp/engine-and-systems.md#displaysettings)).

The player's choices are the game's to save: read your own file before `configurePlugins` returns, and write it from the options menu.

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
- [Plugins in C++](../reference/cpp/plugins.md): `plugin<P>()`, `Config`, `Settings` and `PluginConfigs`.
- [Plugins](../explanation/plugins.md): when a plugin installs and who owns it.
- [Write a plugin](write-a-plugin.md).
