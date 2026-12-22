#include "tagger/plugin.hpp"

#include "oly/app/engine.hpp"
#include "oly/ecs/world.hpp"

namespace tagger {
  void Plugin::install(oly::app::Engine& engine) {
    engine.world().insertResource(Installed{});
  }
}
