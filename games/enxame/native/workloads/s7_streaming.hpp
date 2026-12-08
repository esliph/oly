#pragma once

#include <array>
#include <cstdint>

#include "s1_horde.hpp"
#include "workload.hpp"

namespace enxame::workloads {
  // Frozen at the first commit of phase 5. S7's horde is S1's at 10 000 enemies; the camera crosses a 2048 x 2048 map that
  // only the region files hold, so the simulation never reads it. Every value is a plan decision, not a measurement.
  inline constexpr uint64_t S7Seed = 7;
  inline constexpr std::array<uint32_t, 1> S7Sizes{10000};
  inline constexpr HordeParameters S7Horde = S1Horde;

  inline constexpr uint32_t S7MapTiles = 2048;
  inline constexpr uint32_t S7ChunkTiles = 32;
  inline constexpr uint32_t S7RegionChunks = 16;
  inline constexpr uint32_t S7MapChunks = S7MapTiles / S7ChunkTiles;
  inline constexpr uint32_t S7Radius = 3;

  // A chunk's openness lookup counts, per tile, the unblocked tiles within this Chebyshev radius inside the chunk. Decoding
  // a chunk builds it, so the weight of a load is the same for any loader. 16 is a measured choice, not a game rule: it
  // makes the first step that loads a row of chunks clearly slower than a step that loads none.
  inline constexpr uint32_t S7OpennessRadius = 16;

  // The path is the square (256, 256) -> (1792, 256) -> (1792, 1792) -> (256, 1792) -> (256, 256), in tiles.
  inline constexpr uint32_t S7PathMinimumTile = 256;
  inline constexpr uint32_t S7PathMaximumTile = 1792;
  inline constexpr uint32_t S7TilesPerStep = 4;
  inline constexpr uint32_t S7StepsPerLap = 4 * (S7PathMaximumTile - S7PathMinimumTile) / S7TilesPerStep;

  inline constexpr uint32_t S7ResidentLaps = 1;
  inline constexpr uint32_t S7StreamingLaps = 2;
  inline constexpr RunLength S7Run{0, (S7ResidentLaps + S7StreamingLaps) * S7StepsPerLap};
}
