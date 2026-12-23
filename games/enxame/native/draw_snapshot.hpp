#pragma once

#include <cstdint>
#include <vector>

#include "oly/app/engine.hpp"
#include "tile_map.hpp"

namespace enxame {

  struct Color {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
  };

  struct Sprite {
    float x;
    float y;
    float size;
    Color color;
  };

  // What the draw reads, filled in app::Extract. The sprites are cleared and refilled each extraction, so the vector keeps its
  // capacity; the blocked tiles are filled again only when the map's version moved since this instance last held them.
  struct DrawSnapshot {
    std::vector<Sprite> sprites;
    std::vector<TilePosition> blockedTiles;
    TilePosition base{0, 0};
    float tileSize = 0.0f;
    bool mapFilled = false;
    uint32_t mapVersion = 0;
  };

  // Adds the DrawSnapshot and the systems extractSprites and, when the World holds a TileMap, extractMap, in app::Extract.
  void addDrawExtraction(oly::app::Engine& engine);

}
