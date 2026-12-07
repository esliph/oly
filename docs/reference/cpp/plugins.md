# Plugins in C++

[Reference](../../README.md#reference) · Why: [Plugins](../../explanation/plugins.md)

Headers: `oly/app/plugin.hpp` for `Plugin`, and `oly/app/engine.hpp` for `installPlugin` and `plugin`. The plugins the engine ships: [Plugins](../plugins/README.md). Turn one on: [Use a plugin](../../how-to/use-a-plugin.md). Write one: [Write a plugin](../../how-to/write-a-plugin.md). The build side: [CMake](../cmake.md#oly_add_plugin-and-oly_add_engine_plugin).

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

## Install and reach

### `Engine::installPlugin`

```cpp
template <class P>
P& installPlugin();
```

Constructs `P`, keeps it, runs its `install` once and returns it. `setUpGame` calls it for each plugin the game turns on, in dependency order. `P` must derive from `oly::app::Plugin` (`installPlugin: the plugin must derive from oly::app::Plugin`) and be default constructible (`installPlugin: the plugin must be default constructible`), or it does not compile. Stops with `OLY_ASSERT` after the first `frame` call (`installPlugin: plugin "<type>" installed after the first frame call`) and for a type already installed (`installPlugin: plugin "<type>" already installed`).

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
