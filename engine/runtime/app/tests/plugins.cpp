#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "components.hpp"
#include "log.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/plugin.hpp"
#include "oly/app/plugin_configs.hpp"

using oly::app::Engine;
using oly::app::Plugin;
using oly::app::Res;
using oly::app::Update;

namespace {

  std::vector<std::string> g_events;

  struct InstallCounter : Plugin {
    int installs = 0;

    void install(Engine&) override {
      ++installs;
    }
  };

  struct ConfiguredPluginConfig {
    uint32_t slots = 4;
  };

  struct ConfiguredPlugin : Plugin {
    using Config = ConfiguredPluginConfig;

    Config received;

    explicit ConfiguredPlugin(Config config = {})
      : received(config) {}

    void install(Engine&) override {}
  };

  struct UnrelatedConfigPlugin : Plugin {
    struct Config {};

    void install(Engine&) override {}
  };

  struct FirstPlugin : Plugin {
    ~FirstPlugin() override {
      g_events.push_back("first");
    }

    void install(Engine&) override {}
  };

  struct SecondPlugin : Plugin {
    ~SecondPlugin() override {
      g_events.push_back("second");
    }

    void install(Engine&) override {}
  };

  struct Ticks {
    int count = 0;
  };

  struct TickingPlugin : Plugin {
    void install(Engine& engine) override {
      engine.world().insertResource(Ticks());
      engine.addSystem<&tick>(Update{}, "tick");
    }

    static void tick(Res<Ticks> ticks) {
      ++ticks->count;
    }
  };

  struct ObservingPlugin : Plugin {
    oly::ecs::World* world = nullptr;
    oly::ecs::ObserverId observer = 0;

    ~ObservingPlugin() override {
      world->removeObserver(observer);
    }

    void install(Engine& engine) override {
      world = &engine.world();
      observer = world->onAdd<Position>(onPositionAdded, this);
    }

    static void onPositionAdded(oly::ecs::ObserverContext&) {
      g_events.push_back("added");
    }
  };

  struct SchedulingPlugin : Plugin {
    int pendingTasks = 0;

    ~SchedulingPlugin() override {
      g_events.push_back("destroyed");
    }

    void install(Engine& engine) override {
      engine.schedule().every(1.0, tick, this, onDiscard);
      ++pendingTasks;
    }

    static void tick(oly::app::TaskContext&) {}

    static void onDiscard(void* payload) {
      SchedulingPlugin* plugin = *static_cast<SchedulingPlugin**>(payload);

      --plugin->pendingTasks;
      g_events.push_back("discarded");
    }
  };

}

TEST_CASE("installPlugin runs install once and plugin<P> returns the same instance") {
  oly::ecs::World world;
  Engine engine(world);

  InstallCounter& installed = engine.installPlugin<InstallCounter>();

  CHECK(installed.installs == 1);
  CHECK(&engine.plugin<InstallCounter>() == &installed);
}

TEST_CASE("installPlugin passes the config to the plugin") {
  oly::ecs::World world;
  Engine engine(world);

  ConfiguredPlugin& installed = engine.installPlugin<ConfiguredPlugin>({.slots = 9});

  CHECK(installed.received.slots == 9);
}

TEST_CASE("installPlugin with no config gives the plugin its defaults") {
  oly::ecs::World world;
  Engine engine(world);

  ConfiguredPlugin& installed = engine.installPlugin<ConfiguredPlugin>();

  CHECK(installed.received.slots == 4);
}

TEST_CASE("PluginConfigs take returns the config set, then the default") {
  oly::app::PluginConfigs configs;

  configs.set<ConfiguredPlugin>({.slots = 2});

  CHECK(configs.take<ConfiguredPlugin>().slots == 2);
  CHECK(configs.take<ConfiguredPlugin>().slots == 4);
}

TEST_CASE("PluginConfigs set replaces an earlier config for the same plugin") {
  oly::app::PluginConfigs configs;

  configs.set<ConfiguredPlugin>({.slots = 2});
  configs.set<ConfiguredPlugin>({.slots = 3});

  CHECK(configs.take<ConfiguredPlugin>().slots == 3);

  configs.checkAllTaken();
}

TEST_CASE("installPluginFrom installs a plugin without a Config the usual way") {
  oly::ecs::World world;
  Engine engine(world);
  oly::app::PluginConfigs configs;

  InstallCounter& installed = oly::app::installPluginFrom<InstallCounter>(engine, configs);

  CHECK(installed.installs == 1);
  CHECK(&engine.plugin<InstallCounter>() == &installed);
}

TEST_CASE("installPluginFrom gives a plugin with a Config the config set for it") {
  oly::ecs::World world;
  Engine engine(world);
  oly::app::PluginConfigs configs;

  configs.set<ConfiguredPlugin>({.slots = 6});

  ConfiguredPlugin& installed = oly::app::installPluginFrom<ConfiguredPlugin>(engine, configs);

  CHECK(installed.received.slots == 6);

  configs.checkAllTaken();
}

TEST_CASE("installPluginFrom installs a plugin whose Config it cannot be built from the usual way") {
  oly::ecs::World world;
  Engine engine(world);
  oly::app::PluginConfigs configs;

  UnrelatedConfigPlugin& installed = oly::app::installPluginFrom<UnrelatedConfigPlugin>(engine, configs);

  CHECK(&engine.plugin<UnrelatedConfigPlugin>() == &installed);
}

TEST_CASE("HasPluginConfig needs a plugin constructible from its Config") {
  static_assert(oly::app::HasPluginConfig<ConfiguredPlugin>);
  static_assert(!oly::app::HasPluginConfig<UnrelatedConfigPlugin>);
  static_assert(!oly::app::HasPluginConfig<InstallCounter>);
}

TEST_CASE("plugins are destroyed in reverse install order") {
  g_events.clear();

  oly::ecs::World world;

  {
    Engine engine(world);

    engine.installPlugin<FirstPlugin>();
    engine.installPlugin<SecondPlugin>();
  }

  CHECK(g_events == std::vector<std::string>{"second", "first"});
}

TEST_CASE("a plugin keeps state reachable from its systems through a resource") {
  oly::ecs::World world;
  Engine engine(world);

  engine.installPlugin<TickingPlugin>();
  engine.frame(0.0);

  engine.frame(1.0 / 60);

  CHECK(world.resource<Ticks>().count == 1);

  CHECK_INVARIANTS(world);
}

TEST_CASE("after the Engine is destroyed, the World runs no observer of its plugins") {
  g_events.clear();

  oly::ecs::World world;

  {
    Engine engine(world);

    engine.installPlugin<ObservingPlugin>();
    world.spawn(Position{1, 2});
  }

  world.spawn(Position{3, 4});

  CHECK(g_events == std::vector<std::string>{"added"});

  CHECK_INVARIANTS(world);
}

TEST_CASE("a pending task of a plugin is discarded before the plugin is destroyed") {
  g_events.clear();

  oly::ecs::World world;

  {
    Engine engine(world);

    engine.installPlugin<SchedulingPlugin>();
  }

  CHECK(g_events == std::vector<std::string>{"discarded", "destroyed"});
}
