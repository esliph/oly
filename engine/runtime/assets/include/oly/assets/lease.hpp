#pragma once

#include <cstdint>

#include "oly/assets/handle.hpp"

namespace oly::assets {

  // A staged change of an owner lease: +1 for a load or an acquire, -1 for a release.
  struct LeaseChange {
    UntypedHandle handle;
    int32_t delta = 0;
  };

}
