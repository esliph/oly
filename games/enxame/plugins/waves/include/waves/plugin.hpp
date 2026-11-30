#pragma once

#include <cstdint>

#include "oly/app/plugin.hpp"

namespace waves {
  // The clock of the waves, a World resource that install inserts when the World has none.
  struct WaveClock {
    uint32_t stepsPerWave = 60;
    uint32_t stepInWave = 0;
    uint32_t wavesCompleted = 0;
  };

  // The set of the systems that advance WaveClock, so a system that reads it orders itself against them.
  struct Clock {};

  // Owns the machine and the clock: `assault` from the first step of a wave until its last, `intermission` from then to the next wave.
  class Plugin final : public oly::app::Plugin {
   public:
    void install(oly::app::Engine& engine) override;
  };
}
