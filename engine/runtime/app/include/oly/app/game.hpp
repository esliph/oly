#pragma once

#include "oly/app/plugin_configs.hpp"

namespace oly::app {
  class Engine;

  // Defined by the code oly_add_game generates (game_setup.generated.cpp): declares the game's schema (declareSchema),
  // then installs the game's plugins in dependency order, each with the Config set for it in configs (or its defaults).
  // A config set for a plugin the game does not turn on stops (OLY_ASSERT). Called once per Engine, before the first
  // frame: by olyEngineCreate, with no configs, and by runGame on native (a main that drives the loop itself calls it).
  void setUpGame(Engine& engine, PluginConfigs configs = {});
}
