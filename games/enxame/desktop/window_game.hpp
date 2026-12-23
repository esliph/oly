#pragma once

#include <cstdint>
#include <string>

#include "oly/native_host/game.hpp"
#include "scenario.hpp"

namespace enxame {

  // runGame<G> needs a default-constructible game, so main hands the choice over through this setter.
  void setWindowScenario(ScenarioId scenario, uint32_t size, std::string assetDirectory, std::string frameReportPath);

  class EnxameGame : public oly::native_host::Game {
   public:
    EnxameGame();

    void onStart(oly::app::Engine& engine, oly::native_host::Window& window) override;
  };

}
