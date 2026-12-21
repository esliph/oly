#pragma once

#include <cstdint>

#include "oly/app/plugin.hpp"

namespace oly::tuning {
  // Frame side: the plugin copies gain to AppliedGain at the start of each frame, so a change written in frame N shows in
  // AppliedGain in frame N + 1.
  struct FrameSettings {
    float gain = 1.0f;
  };

  // Simulation side: the plugin adds step to Total in each fixed step, so a change takes effect from the next step.
  struct SimulationSettings {
    int32_t step = 1;
  };

  struct AppliedGain {
    float value = 0.0f;
  };

  struct Total {
    int32_t value = 0;
  };

  struct Config {
    uint32_t slots = 8;
    FrameSettings frame = {};
    SimulationSettings simulation = {};
  };

  // Test plugin of the Config and Settings convention: slots is read once at install, the two Settings are changed while the
  // game runs, each on the side where the plugin applies it.
  class Plugin : public app::Plugin {
   private:
    tuning::Config config_;

   public:
    using Config = tuning::Config;

    explicit Plugin(Config config = {});

    void install(app::Engine& engine) override;

    uint32_t slots() const noexcept {
      return config_.slots;
    }
  };
}
