# Write a plugin

[Docs](../README.md#how-to-guides) · Concept: [Plugins](../explanation/concepts/plugins.md)

Use this to make engine-level functionality that several games reuse: components, events and the systems that act on them. It assumes you know how a game turns a plugin on ([Use a plugin](use-a-plugin.md)) and how systems and observers work ([Engine, loop and systems](../explanation/concepts/engine-and-systems.md)).

## 1. Make the folder

A plugin is a folder with its own CMake target:

```
lifetime/
  CMakeLists.txt
  lifetime.oly                     components, tags and events (optional)
  include/lifetime/plugin.hpp  class lifetime::Plugin
  src/plugin.cpp                   install and the systems
```

## 2. Declare it in CMake

`CMakeLists.txt` declares the plugin, the modules it uses and the plugins it needs:

```cmake
oly_add_plugin(NAME lifetime SCHEMA lifetime.oly DEPENDS ecs app)
```

| Argument | Meaning |
|---|---|
| `NAME` | the plugin name: target `<name>`, namespace `<name>`, headers in `include/<name>/` |
| `SCHEMA` | the plugin's `.oly`; the build generates `<name>/schema.generated.hpp` from it |
| `DEPENDS` | the modules the plugin includes |
| `PLUGINS` | the plugins this one needs; they install before it |

The sources are every `src/*.cpp`. A plugin that only declares types, with no `src/` and no `plugin.hpp`, has no install: the game gets its types and nothing runs. A plugin of the engine itself uses `oly_add_engine_plugin`, which names the target `oly_<name>` and the namespace `oly::<name>` ([CMake](../reference/cmake.md#oly_add_plugin-and-oly_add_engine_plugin)).

## 3. Declare its types

A plugin `.oly` declares components, tags, events, structs, enums, resources and actions, and a field may name a struct or an enum of a plugin in `PLUGINS` by its qualified name (`tally: counting::Tally`); naming any other plugin stops the build. A state in it stops the build, because its id is fixed in each game's header and would depend on the game's other plugins. An action of the plugin is a handle in the plugin's namespace (`oly::<name>::poke` for an engine plugin, `<name>::poke` for a public one), declared in every `Engine` that installs the plugin:

```
component Lifetime { seconds: f32 }
```

## 4. Write the class

The class derives from `oly::app::Plugin`, has a default constructor and implements `install`:

```cpp
#pragma once

#include <cstdint>

#include "oly/app/plugin.hpp"

namespace lifetime {
  struct ExpiredCount {
    uint32_t value = 0;
  };

  struct Expiry {};

  class Plugin : public app::Plugin {
   public:
    void install(app::Engine& engine) override;
  };
}
```

`install` registers the plugin's systems, handlers, hooks and observers. The plugin's state is a resource in the `World`, and a system declares it as a parameter ([Resources](../reference/cpp/world-and-entities.md#resources)):

```cpp
#include "lifetime/plugin.hpp"

#include "oly/app/engine.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/app/system_parameters.hpp"
#include "lifetime/schema.generated.hpp"

namespace lifetime {
  namespace {
    void expire(app::Query<Lifetime> lifetimes, app::Res<ExpiredCount> expiredCount, app::Commands commands, const app::StepInfo& step) {
      lifetimes.each([&](ecs::Entity entity, Lifetime& lifetime) {
        lifetime.seconds -= step.fixedDeltaTime;

        if (lifetime.seconds <= 0) {
          commands.destroy(entity);
          ++expiredCount->value;
        }
      });
    }
  }

  void Plugin::install(app::Engine& engine) {
    engine.world().insertResource(ExpiredCount{});
    engine.addPhase<Expiry>(app::FixedStep{}).after<app::Update>().before<app::UpdateAfter>();
    engine.addSystem<&expire>(Expiry{}, "expire");
  }
}
```

The system runs in a phase of its own. A script system of a web game is exclusive and TS cannot order it against a system it did not register, so a plugin system placed in `Update` or `UpdateAfter` would conflict with every script system of that phase ([Known limitations](../reference/limits.md)).

Inside `install`, `engine.plugin<Q>()` reaches a plugin that installed earlier, for example one listed in `PLUGINS` ([Plugins in C++](../reference/cpp/plugins.md#engineplugin)).

A plugin that registers observers removes them in its destructor, and a plugin system that must see the game's work of the step declares its own phase with `addPhase`, ordered after `Update`, instead of asking for a place at the end of one. Both rules are in [Plugins](../explanation/concepts/plugins.md).

## 5. Follow the rules for plugin code

- Include only the public headers of the modules in `DEPENDS` and the plugins in `PLUGINS`; never another module's `detail/`.
- Never name a game: a plugin serves every game.
- Use no path relative to the repository root: the plugin is its own target, and its `.oly` reaches `oly-schema` as an argument.

The `oly.lint.boundaries` test checks these rules, and that nothing in `engine/` includes a plugin.

## See also

- [Plugins](../explanation/concepts/plugins.md): lifetime, ownership and order.
- [Plugins in C++](../reference/cpp/plugins.md): `Plugin`, `installPlugin` and `plugin`.
- [Use a plugin](use-a-plugin.md): turn it on in a game.
- [Schema](../explanation/concepts/schema.md#types-that-come-from-plugins): how the build merges the plugin's types.
