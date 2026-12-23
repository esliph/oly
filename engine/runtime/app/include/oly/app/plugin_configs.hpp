#pragma once

#include <memory>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "oly/app/engine.hpp"
#include "oly/app/plugin.hpp"
#include "oly/core/assert.hpp"
#include "oly/core/type_name.hpp"

namespace oly::app {

  // One Config per plugin type, set by the game before setUpGame installs the plugins.
  class PluginConfigs {
   private:
    struct Entry {
      std::shared_ptr<void> config;
      std::string_view typeName;
    };

    std::unordered_map<PluginKey, Entry> entries_;

   public:
    // A second set for the same plugin replaces the first.
    template <HasPluginConfig P>
    void set(typename P::Config config) {
      entries_.insert_or_assign(pluginKey<P>(), Entry{std::make_shared<typename P::Config>(std::move(config)), oly::core::typeName<P>()});
    }

    // Removes and returns the config set for P, or a default one when none was set.
    template <HasPluginConfig P>
    typename P::Config take() {
      const auto found = entries_.find(pluginKey<P>());

      if (found == entries_.end()) {
        return typename P::Config{};
      }

      typename P::Config config = std::move(*static_cast<typename P::Config*>(found->second.config.get()));

      entries_.erase(found);

      return config;
    }

    // setUpGame calls it after the last plugin is installed: a config left over is for a plugin the game does not turn on.
    void checkAllTaken() const {
      OLY_ASSERT(entries_.empty(), "setUpGame: config set for plugin \"{}\", which the game does not turn on", entries_.begin()->second.typeName);
    }
  };

  // The one form the generated setUpGame emits for every plugin, whether or not it has a Config.
  template <class P>
  P& installPluginFrom(Engine& engine, PluginConfigs& configs) {
    if constexpr (HasPluginConfig<P>) {
      return engine.installPlugin<P>(configs.take<P>());
    } else {
      return engine.installPlugin<P>();
    }
  }

}
