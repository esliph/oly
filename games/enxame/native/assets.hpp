#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "chunk_format.hpp"
#include "oly/assets/server.hpp"
#include "schema.generated.hpp"

namespace game {
  // pixels is RGBA8, row-major, width * height * 4 bytes.
  struct Atlas {
    std::vector<enxame::SpriteRectangle> sprites;
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> pixels;
  };

  // The sprite of each terrain value, an index into the atlas's sprites.
  struct Tileset {
    std::vector<uint16_t> sprites;
  };

  // What decodeChunk gives: openness is the decode's weight, kept so a streamed chunk weighs what the naive store's does.
  struct Chunk {
    std::vector<uint16_t> layers;
    std::vector<enxame::Deposit> deposits;
    std::vector<uint16_t> openness;
  };
}

namespace enxame {
  inline constexpr std::string_view TilesetPath = "enxame.tileset";
  inline constexpr std::string_view AtlasPath = "enxame.atlas";

  // ".atlas", ".tileset" and ".region" (a chunk is "<region file>#<entry>", see chunkPath). Native builds only: the atlas
  // reads its pixels with SDL's BMP loader.
  void registerAssetLoaders(oly::assets::AssetServer& server);
}
