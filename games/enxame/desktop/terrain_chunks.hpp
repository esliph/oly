#pragma once

#include <cstdint>

#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/render2d/atlas.hpp"
#include "tile_map.hpp"

namespace enxame {

  // A World resource of the window build only: the TileMap version the chunk entities show.
  struct TerrainVersion {
    uint32_t synced = 0;
  };

  void createTerrainChunks(oly::app::Engine& engine, oly::assets::Handle<oly::render2d::Atlas> atlas);

  uint16_t terrainTile(const TileMap& map, TilePosition tile);

  void syncTerrainChunks(oly::app::Res<const TileMap> map, oly::app::Res<TerrainVersion> version, oly::app::Query<const oly::essentials2d::Position, const oly::render2d::TileChunk> chunks, oly::app::Lookup<oly::render2d::TileChunk> writable);

}
