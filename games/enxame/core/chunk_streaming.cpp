#include "chunk_streaming.hpp"

#include <algorithm>
#include <cmath>

#include "s7_streaming.hpp"

namespace enxame {

  namespace {

    constexpr float WorldSizeOfTile = workloads::S7Horde.tileSize;
    constexpr uint32_t SideTiles = workloads::S7PathMaximumTile - workloads::S7PathMinimumTile;
    constexpr uint32_t SideSteps = SideTiles / workloads::S7TilesPerStep;

    int32_t chunkOf(float coordinate, float chunkSize) {
      return static_cast<int32_t>(std::floor(coordinate / chunkSize));
    }

  }

  std::vector<ChunkCoordinate> chunksNear(float cameraX, float cameraY, float tileSize, uint32_t radius) {
    const float chunkSize = tileSize * static_cast<float>(workloads::S7ChunkTiles);
    const int32_t centerX = chunkOf(cameraX, chunkSize);
    const int32_t centerY = chunkOf(cameraY, chunkSize);

    const int32_t reach = static_cast<int32_t>(radius);
    const int32_t last = static_cast<int32_t>(workloads::S7MapChunks) - 1;

    std::vector<ChunkCoordinate> chunks;

    for (int32_t y = std::max(centerY - reach, 0); y <= std::min(centerY + reach, last); ++y) {
      for (int32_t x = std::max(centerX - reach, 0); x <= std::min(centerX + reach, last); ++x) {
        chunks.push_back({x, y});
      }
    }

    return chunks;
  }

  std::pair<float, float> CameraPath::positionAt(uint32_t step) const {
    const uint32_t lapStep = step % workloads::S7StepsPerLap;
    const uint32_t side = lapStep / SideSteps;

    const float along = static_cast<float>(workloads::S7PathMinimumTile + (lapStep % SideSteps) * workloads::S7TilesPerStep);
    const float minimum = static_cast<float>(workloads::S7PathMinimumTile);
    const float maximum = static_cast<float>(workloads::S7PathMaximumTile);

    std::pair<float, float> tile{minimum, minimum};

    switch (side) {
      case 0:
        tile = {along, minimum};
        break;
      case 1:
        tile = {maximum, along};
        break;
      case 2:
        tile = {maximum + minimum - along, maximum};
        break;
      default:
        tile = {minimum, maximum + minimum - along};
        break;
    }

    return {tile.first * WorldSizeOfTile, tile.second * WorldSizeOfTile};
  }

}
