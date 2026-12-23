#pragma once

#include <cstdint>

namespace render2d_testing {

  struct Rgba {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t alpha;

    friend bool operator==(Rgba, Rgba) = default;
  };

}
