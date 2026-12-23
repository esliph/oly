#pragma once

#include <cstdint>
#include <type_traits>

namespace oly::app {

  class Engine;

  using PluginKey = uint32_t;

  template <class P>
  concept HasPluginConfig = requires { typename P::Config; } && std::is_constructible_v<P, typename P::Config>;

  // The Engine owns the instance and destroys it in reverse install order, after discarding the pending tasks, so a task's
  // discard may still reach the plugin through its payload.
  class Plugin {
   public:
    // Observers belong to the World, which outlives the Engine: a destructor removes the ones install registered
    // (World::removeObserver), or the World would call into a destroyed plugin.
    virtual ~Plugin() = default;

    virtual void install(Engine& engine) = 0;
  };

  namespace detail {

    PluginKey nextPluginKey() noexcept;

  }

  // Dense per process, like eventKey.
  template <class P>
  PluginKey pluginKey() noexcept {
    static const PluginKey key = detail::nextPluginKey();
    return key;
  }

}
