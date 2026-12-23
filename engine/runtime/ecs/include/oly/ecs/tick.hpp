#pragma once

#include <cstdint>

namespace oly::ecs {

  using Tick = uint64_t;

  struct ChangeTicks {
    Tick current;
    Tick lastRun;
  };

}
