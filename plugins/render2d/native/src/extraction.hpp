#pragma once

#include "oly/app/engine.hpp"

namespace oly::render2d::detail {
  // Adds the DrawList snapshot, the ChunkVersions frame resource and the system "render2d.extractDrawList".
  void addExtraction(app::Engine& engine);
}
