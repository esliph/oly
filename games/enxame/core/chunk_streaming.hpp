#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include "chunk_format.hpp"

namespace enxame {

  // The chunks within `radius` of the one under the camera, sorted by y then x and clipped to the map.
  std::vector<ChunkCoordinate> chunksNear(float cameraX, float cameraY, float tileSize, uint32_t radius);

  // The closed square of S7, in world units; step and step + a lap are the same point.
  class CameraPath {
   public:
    std::pair<float, float> positionAt(uint32_t step) const;
  };

}
