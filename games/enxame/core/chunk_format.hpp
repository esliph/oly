#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace enxame {
  struct ChunkCoordinate {
    int32_t x;
    int32_t y;
  };

  struct Deposit {
    uint16_t x;
    uint16_t y;
    uint16_t kind;
    uint16_t amount;

    friend bool operator==(const Deposit&, const Deposit&) = default;
  };

  // layers holds four u16 per tile (terrain, overlay, variant, flags), row-major.
  struct ChunkData {
    std::vector<uint16_t> layers;
    std::vector<Deposit> deposits;
    std::vector<uint16_t> openness; // derived, never stored: one count per tile, row-major (see S7OpennessRadius)
  };

  struct RegionEntry {
    uint32_t offset;
    uint32_t size;
  };

  struct TilesetData {
    std::vector<uint16_t> spriteOfTerrain;
    std::string atlasPath;
  };

  struct SpriteRectangle {
    uint16_t x;
    uint16_t y;
    uint16_t width;
    uint16_t height;

    friend bool operator==(const SpriteRectangle&, const SpriteRectangle&) = default;
  };

  struct AtlasData {
    std::vector<SpriteRectangle> sprites;
    std::vector<std::byte> bitmap;
  };

  // The terrain layer is the blocked flag of TileMap::generate for the same tile of the 2048 x 2048 map drawn from `seed`.
  ChunkData generateChunk(uint64_t seed, ChunkCoordinate coordinate);

  std::vector<std::byte> encodeChunk(const ChunkData& chunk);
  std::optional<ChunkData> decodeChunk(std::span<const std::byte> bytes); // std::nullopt when truncated or malformed

  std::string regionPath(ChunkCoordinate coordinate); // "r.<rx>.<ry>.region"
  uint32_t regionEntry(ChunkCoordinate coordinate); // row-major index in its region
  uint32_t regionEntryPosition(uint32_t entry); // where the entry's eight bytes start in the file
  std::optional<RegionEntry> decodeRegionEntry(std::span<const std::byte> bytes);
  std::vector<std::byte> encodeRegion(std::span<const std::vector<std::byte>> payloads); // one per entry

  std::vector<std::byte> encodeTileset(const TilesetData& tileset);
  std::optional<TilesetData> decodeTileset(std::span<const std::byte> bytes);

  std::vector<std::byte> encodeAtlas(const AtlasData& atlas);
  std::optional<AtlasData> decodeAtlas(std::span<const std::byte> bytes);

  // An uncompressed 24-bit BMP of side x side pixels, each quadrant its own colour.
  std::vector<std::byte> makeQuadrantBitmap(uint32_t side);
}
