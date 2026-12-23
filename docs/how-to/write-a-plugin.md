# Write a plugin

[Docs](../README.md#how-to-guides)

Move components, events and the systems that act on them into a plugin, so that one game keeps them apart from its own code or several games share them. It assumes a game made by `oly new` ([The game template](../reference/game-template.md)) and that you know how a game turns a plugin on ([Use a plugin](use-a-plugin.md)). The example is a `lifetime` plugin that destroys an entity when its time runs out.

## 1. Make the folder

In the game's repository:

```
plugins/lifetime/
  CMakeLists.txt
  lifetime.oly
  include/lifetime/plugin.hpp
  src/plugin.cpp
```

## 2. Declare it in CMake

`plugins/lifetime/CMakeLists.txt`:

```cmake
oly_add_plugin(NAME lifetime SCHEMA lifetime.oly DEPENDS ecs app)
```

`NAME` is the target, the namespace (`lifetime::`) and the folder under `include/`. `DEPENDS` lists the modules the plugin includes, and `PLUGINS` the plugins it needs, which install before it. Every `src/*.cpp` is a source. With no `src/` and no `plugin.hpp`, the plugin only shares its types and installs nothing.

## 3. Declare its types

`plugins/lifetime/lifetime.oly`:

```
component Lifetime { seconds: f32 }
resource ExpiredCount { value: u32 }
```

The build generates `lifetime/schema.generated.hpp`, with the types in namespace `lifetime`. A field may name a struct or an enum of a plugin in `PLUGINS` by its qualified name (`tally: counting::Tally`).

## 4. Write the class

`plugins/lifetime/include/lifetime/plugin.hpp`:

```cpp
#pragma once

#include "oly/app/plugin.hpp"

namespace lifetime {
  // The phase of the plugin, in the fixed step, after the game's work of the step.
  struct Expiry {};

  class Plugin final : public oly::app::Plugin {
   public:
    void install(oly::app::Engine& engine) override;
  };
}
```

The class has a default constructor. Inside `namespace lifetime`, name the engine's types in full (`oly::app::`, `oly::ecs::`).

## 5. Install the systems

`plugins/lifetime/src/plugin.cpp`:

```cpp
#include "lifetime/plugin.hpp"

#include "lifetime/schema.generated.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"

namespace lifetime {
  namespace {
    void expire(oly::app::Query<Lifetime> lifetimes, oly::app::Res<ExpiredCount> expiredCount, oly::app::Commands commands, const oly::app::StepInfo& step) {
      lifetimes.each([&](oly::ecs::Entity entity, Lifetime& lifetime) {
        lifetime.seconds -= step.fixedDeltaTime;

        if (lifetime.seconds <= 0.0f) {
          commands.destroy(entity);
          ++expiredCount->value;
        }
      });
    }
  }

  void Plugin::install(oly::app::Engine& engine) {
    if (engine.world().tryResource<ExpiredCount>() == nullptr) {
      engine.world().insertResource(ExpiredCount{0});
    }

    engine.addPhase<Expiry>(oly::app::FixedStep{}).after<oly::app::UpdateAfter>();
    engine.addSystem<&expire>(Expiry{}, "lifetime.expire");
  }
}
```

- Insert the plugin's resources only when the `World` has none, so a value the game inserted first stays.
- Give the systems a phase of their own. A TypeScript system is exclusive, so a plugin system in `Update` or `UpdateAfter` conflicts with every TypeScript system there, and the game has to order them against it by name.
- Order the phase against every phase of its schedule, those of the engine's plugins included: two phases with no order between them stop the first frame. A plugin cannot order itself against a plugin it does not declare, so the game does: with `camera2d` on, whose phase `Framing` is also after `UpdateAfter`, the game calls `engine.phase<lifetime::Expiry>().after<oly::camera2d::Framing>()`.
- Prefix the system names with the plugin's name: a name is unique in the `Engine`.

`engine.plugin<Q>()` reaches, inside `install`, a plugin listed in `PLUGINS`. A plugin that registers observers keeps their ids and removes them in its destructor with `World::removeObserver`, because the `World` outlives the plugin.

## 6. Give it options

A plugin whose behavior a game or a player tunes declares a `Config` and, for what changes while the game runs, a `Settings`, in its namespace next to `Plugin` ([Plugins in C++](../reference/cpp/plugins.md#config-and-settings)). In `plugins/lifetime/include/lifetime/plugin.hpp`:

```cpp
namespace lifetime {
  struct Settings {
    float speed = 1.0f;
  };

  struct Config {
    uint32_t capacity = 1024;
    Settings settings = {};
  };

  class Plugin final : public oly::app::Plugin {
   private:
    Config config_;

   public:
    using Config = lifetime::Config;

    explicit Plugin(Config config = {});

    void install(oly::app::Engine& engine) override;
  };
}
```

- `Config` holds what is read once, at install, and the initial `Settings`. `Settings` holds only what the plugin applies while the game runs: a field that applies only at install does not belong in it, because a change would do nothing.
- Declare `Config` in the namespace and name it as `lifetime::Config` for the member: a nested type with default values cannot be a default argument of its own class.
- `Plugin` stays default constructible, so a game that sets nothing gets the defaults.
- In `install`, insert the `Settings` from `config_.settings` on the side where the plugin applies it: `engine.insertFrameResource(config_.settings)` for a frame-side plugin, `engine.world().insertResource(config_.settings)` for a simulation-side one. The systems read it as `FrameRes<const Settings>` or `Res<const Settings>`. The game writes the same resource with a mutable parameter.
- Apply a change at a point you document, and compare with the last value you applied when applying has a cost. Stop with `OLY_ASSERT` on an invalid value, naming the `Settings` type and the field.
- Keep `Config` and `Settings` out of the `.oly`: the schema declares the game's data, not how a plugin is tuned.

Document both on the plugin's reference page, with the side of the `Settings` and when a change applies ([Use a plugin](use-a-plugin.md#4-set-its-options) shows the game's side).

## 7. Save what the schema cannot describe

A save holds the plugin's components and `.oly` resources with no code. A C++ resource is left out, and most hold what a `RebuildDerived` system builds again. For one that nothing can rebuild and whose length varies, such as the entities that expired in the last step, register two functions. In `src/plugin.cpp`, with `struct RecentlyExpired { std::vector<oly::ecs::Entity> entities; };` in the plugin's header:

```cpp
#include <cstring>
#include <expected>
#include <span>
#include <string>
#include <vector>

void writeExpired(const RecentlyExpired& expired, std::vector<std::byte>& bytes) {
  const std::span<const std::byte> entities = std::as_bytes(std::span(expired.entities));

  bytes.insert(bytes.end(), entities.begin(), entities.end());
}

std::expected<RecentlyExpired, std::string> readExpired(std::span<const std::byte> bytes) {
  if (bytes.size() % sizeof(oly::ecs::Entity) != 0) {
    return std::unexpected("the size is not a whole number of entities");
  }

  RecentlyExpired expired{std::vector<oly::ecs::Entity>(bytes.size() / sizeof(oly::ecs::Entity))};

  if (!bytes.empty()) {
    std::memcpy(expired.entities.data(), bytes.data(), bytes.size());
  }

  return expired;
}
```

In `install`, after the resource is in the `World`:

```cpp
engine.world().insertResource(RecentlyExpired{});
engine.saveResource("lifetime::RecentlyExpired", writeExpired, readExpired);
```

- Check every size and count in `read` before you use it: the bytes come from a file. An error refuses the save and changes nothing.
- Write no padding, and nothing that depends on the thread count, so that equal games give equal saves.
- An `Entity` keeps its meaning after a restore. An asset handle does not: keep it in a `.oly` type.
- When the layout changes, keep `read` able to load the old bytes, for example with a version number in front.

## 8. Turn it on in the game

In `cmake/game.cmake`, add the folder before `oly_add_game` and list the plugin in `PLUGINS`:

```cmake
add_subdirectory(plugins/lifetime)

oly_add_game(<target>
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${gameSources}
  DEPENDS ecs app input native_host
  PLUGINS lifetime)
```

Build with `./oly build`. The game's code names the types as `lifetime::Lifetime`, and the generated `setUpGame` installs the plugin:

```cpp
commands.spawn(oly::essentials2d::Position{0.0f, 0.0f}, lifetime::Lifetime{2.0f});
```

## 9. Share it between games

Give each game the same plugin folder, for example a repository of its own added as a git submodule at `plugins/lifetime`, and repeat step 8 in each game. Move a game's `.oly` entries into the plugin's `.oly` and its systems into `install`; the game's code changes only in the namespace of the types.

A web game lists the plugin the same way, imports `../schema/lifetime.generated.js` and passes `lifetime` in `namespaces` ([Use a plugin](use-a-plugin.md#in-typescript)). It uses the plugin's types through the generated schema and writes no install code: the plugin's systems run in the WASM.

## 10. Follow the rules for plugin code

- Include only the public headers of the modules in `DEPENDS` and of the plugins in `PLUGINS`, never a `detail/` folder.
- Never name a game: the plugin serves every game that lists it.
- Use no path relative to the repository root: the plugin is its own target.

## See also

- [Plugins in C++](../reference/cpp/plugins.md): `oly::app::Plugin`, `installPlugin`, `plugin`, `Config` and `Settings`.
- [Engine and systems in C++](../reference/cpp/engine-and-systems.md#enginesaveresource): `saveResource`.
- [CMake](../reference/cmake.md): `oly_add_plugin` and its arguments.
- [Loop](../reference/contract/loop.md): phases and their order.
- [Known limitations](../reference/limits.md): what a plugin cannot give the C API and TypeScript.
- [Plugins](../explanation/plugins.md): ownership, and why order never depends on install order.
- [Use a plugin](use-a-plugin.md).
