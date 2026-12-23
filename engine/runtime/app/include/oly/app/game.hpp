#pragma once

#include "oly/app/plugin_configs.hpp"

namespace oly::app {

  class Engine;

  // Defined by the code oly_add_game generates (game_setup.generated.cpp). Called once per Engine, before the first frame: by
  // olyEngineCreate, with no configs, and by runGame on native (a main that drives the loop itself calls it).
  void setUpGame(Engine& engine, PluginConfigs configs = {});

}
