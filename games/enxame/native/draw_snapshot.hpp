#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/camera2d/plugin.hpp"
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
    oly::camera2d::Camera camera{}; // until the late camera replaces it
  };

  // Adds the DrawSnapshot and the systems extractSprites and, when the World holds a TileMap, extractMap, in app::Extract. A
  // non-empty before names a system of Extract that must run after them, such as an exclusive one that reads the World.
  void addDrawExtraction(oly::app::Engine& engine, std::string_view before = {});
}
