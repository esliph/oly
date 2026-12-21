# Plugins in C++

[Reference](../../README.md#reference) · Why: [Plugins](../../explanation/plugins.md)

Headers: `oly/app/plugin.hpp` for `Plugin`, `oly/app/engine.hpp` for `installPlugin` and `plugin`, and `oly/app/plugin_configs.hpp` for `PluginConfigs`. The plugins the engine ships: [Plugins](../plugins/README.md). Turn one on: [Use a plugin](../../how-to/use-a-plugin.md). Write one: [Write a plugin](../../how-to/write-a-plugin.md). The build side: [CMake](../cmake.md#oly_add_plugin-and-oly_add_engine_plugin).

## Write the class

### `oly::app::Plugin`

```cpp
class Plugin {
 public:
  virtual ~Plugin() = default;

  virtual void install(Engine& engine) = 0;
};
```

The base class of every plugin. `install` registers the plugin's systems, handlers, hooks and observers, and keeps the plugin's state in resources of the `World`, which its systems declare as `Res<T>`. The `Engine` owns the instance: it discards the pending tasks, then destroys the plugins in reverse install order, while the `World` and the registrations still exist. Observers belong to the `World`, which outlives the `Engine`, so the destructor removes the observers `install` registered ([`World::removeObserver`](world-and-entities.md#worldremoveobserver)).

A plugin is a class named `Plugin` in the plugin's namespace (`<plugin>`, or `oly::<plugin>` for an engine plugin), with a default constructor:

```cpp
namespace <plugin> {
  class Plugin : public oly::app::Plugin {
   public:
    void install(oly::app::Engine& engine) override;
  };
}
```

A plugin that only declares types has no `Plugin` class. The types, actions and machines of the plugin's `.oly` are in the same namespace ([Schema in C++](schema.md#the-kinds-of-entries)).

## Config and Settings

A plugin with options declares two types in its namespace, next to `Plugin`:

```cpp
namespace example {
  struct Settings {
    float volume = 1.0f;
  };

  struct Config {
    uint32_t voices = 32;
    Settings settings = {};
  };

  class Plugin : public oly::app::Plugin {
   public:
    using Config = example::Config;

    explicit Plugin(Config config = {});

    void install(oly::app::Engine& engine) override;
  };
}
```

- `Config` is read once, when the plugin is installed: a change applies at the next start of the game. It holds the fields read at install and the initial `Settings` (`Config::settings`).
- `Settings` holds only the fields the plugin applies while the game runs. A plugin with `Settings` always has a `Config`, even one with only `settings`, so a game sets every initial value one way. A plugin with only restart-only fields has a `Config` and no `Settings`.
- Both are aggregates with default member values: the defaults are the plugin's documented defaults. A member of a `Settings` type has `= {}`, so a designated initializer such as `{.voices = 8}` compiles without a warning.
- `Config` is declared in the namespace, not inside `Plugin`: a default argument `Config config = {}` of a nested type does not compile. `Plugin::Config` names it for [`installPlugin`](#engineinstallplugin) and [`PluginConfigs`](#pluginconfigs).
- `Plugin` stays default constructible, so `installPlugin<P>()` still works and gives the plugin its defaults.
- In `install`, the plugin inserts `Settings` with `Config::settings` on the side of the frame where it applies it: `engine.insertFrameResource` for a frame-side plugin (a device, a draw pass), `engine.world().insertResource` for a simulation-side one. The plugin's reference page says which side.
- A system changes a `Settings` by declaring it mutable on its side: `FrameRes<example::Settings>` in a render phase, `Res<example::Settings>` in a step phase. Between frames, a game writes `engine.frameResource<example::Settings>()` or `world.resource<example::Settings>()`. A frame-side system cannot change a simulation-side `Settings`, and a step system cannot change a frame-side one.
- The plugin applies a change at a point its reference page documents. An invalid value stops with `OLY_ASSERT` at that point, naming the `Settings` type and the field; validating what comes from a player's file or menu is the game's job, before it writes.
- `Config` and `Settings` are not in the schema: a save holds neither, and the C API and the TypeScript client do not see them.

## Install and reach

### `Engine::installPlugin`

```cpp
template <class P>
P& installPlugin();

template <class P>
  requires HasPluginConfig<P>
P& installPlugin(typename P::Config config);
```

Constructs `P`, keeps it, runs its `install` once and returns it. `setUpGame` calls it through [`installPluginFrom`](#pluginconfigs) for each plugin the game turns on, in dependency order. `P` must derive from `oly::app::Plugin` (`installPlugin: the plugin must derive from oly::app::Plugin`) or it does not compile.

The first form needs `P` default constructible (`installPlugin: the plugin must be default constructible`). The second form is enabled when `P::Config` exists (`HasPluginConfig<P>`, in `oly/app/plugin.hpp`): it constructs `P` with `config`, and `P` must be constructible from it (`installPlugin: the plugin must be constructible from its Config`). A plugin whose constructor is `explicit Plugin(Config config = {})` takes both forms, and the first gives it its defaults.

Both forms stop with `OLY_ASSERT` after the first `frame` call (`installPlugin: plugin "<type>" installed after the first frame call`) and for a type already installed (`installPlugin: plugin "<type>" already installed`).

### `Engine::plugin`

```cpp
template <class P>
P& plugin();
```

The installed instance of `P`, to configure it or read its state. Inside `install`, it reaches a plugin installed earlier, such as one the plugin depends on. Stops with `OLY_ASSERT` when `P` is not installed (`plugin: plugin "<type>" not installed`).

```cpp
oly::app::setUpGame(engine);

const uint32_t expired = engine.plugin<lifetime::Plugin>().expiredCount();
```

## Configure the plugins

### `PluginConfigs`

```cpp
class PluginConfigs {
 public:
  template <HasPluginConfig P>
  void set(typename P::Config config);

  template <HasPluginConfig P>
  typename P::Config take();

  void checkAllTaken() const;
};

template <class P>
P& installPluginFrom(Engine& engine, PluginConfigs& configs);
```

Header `oly/app/plugin_configs.hpp`. One `Config` per plugin type, which the game sets before `setUpGame` installs the plugins.

`set<P>` stores a copy; a second `set` for the same `P` replaces the first. It does not compile when `P` has no `Config`. `take<P>` removes the stored config and returns it, or returns `P::Config{}` when none was set. `checkAllTaken` stops with `OLY_ASSERT`, in builds with asserts on, when a config is left over (`setUpGame: config set for plugin "<type>", which the game does not turn on`).

`installPluginFrom<P>` installs `P` with `configs.take<P>()` when `P` has a `Config`, and with `installPlugin<P>()` otherwise. The generated `setUpGame` calls it for every plugin, then `checkAllTaken`.

```cpp
oly::app::PluginConfigs configs;
configs.set<oly::profiler::Plugin>({.frames = 1200});

oly::app::setUpGame(engine, std::move(configs));
```

A native game sets its configs in [`Game::configurePlugins`](../native-host.md#game). `olyEngineCreate` calls `setUpGame(engine)` with no configs, so a web game gets the defaults.
