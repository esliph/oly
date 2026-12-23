#pragma once

#include <cstdint>

#include "oly/app/plugin.hpp"
#include "waves/schema.generated.hpp"

namespace waves {

  // The set of the systems that advance WaveClock, so a system that reads it orders itself against them.
  struct Clock {};

  // Owns the machine and the WaveClock resource, which install inserts with 60 steps per wave when the World has none: `assault` from the first step of a wave until its last, `intermission` from then to the next wave.
  class Plugin final : public oly::app::Plugin {
   public:
    void install(oly::app::Engine& engine) override;
  };

}
