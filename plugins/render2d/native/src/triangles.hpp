#pragma once

#include "oly/app/engine.hpp"

namespace oly::render2d::detail {

  // The snapshot, its emptying and its check, which need no device. A second call for the same Engine does nothing.
  void addTriangles(app::Engine& engine);

}
