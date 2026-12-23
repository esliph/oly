#include "chunk_format.hpp"

#include <algorithm>
#include <iterator>
#include <string>

#include "random.hpp"
#include "s7_streaming.hpp"

namespace enxame {

  namespace {

    constexpr uint32_t RegionMagic = 0x52584e45; // "ENXR"
    constexpr uint32_t TilesetMagic = 0x54584e45; // "ENXT"
    constexpr uint32_t AtlasMagic = 0x41584e45; // "ENXA"
    constexpr uint32_t FormatVersion = 1;
    constexpr uint32_t RegionHeaderBytes = 12;
    constexpr uint32_t TilesPerChunk = workloads::S7ChunkTiles * workloads::S7ChunkTiles;
    constexpr uint32_t LayersPerTile = 4;
    constexpr uint32_t EntriesPerRegion = workloads::S7RegionChunks * workloads::S7RegionChunks;
    constexpr uint32_t BitmapHeaderBytes = 54;
    constexpr uint64_t GoldenGamma = 0x9e3779b97f4a7c15ull;

    void appendU16(std::vector<std::byte>& bytes, uint16_t value) {
      bytes.push_back(static_cast<std::byte>(value & 0xff));
      bytes.push_back(static_cast<std::byte>(value >> 8));
    }

    void appendU32(std::vector<std::byte>& bytes, uint32_t value) {
      appendU16(bytes, static_cast<uint16_t>(value & 0xffff));
      appendU16(bytes, static_cast<uint16_t>(value >> 16));
    }

    class Reader {
     private:
      std::span<const std::byte> bytes_;
      size_t position_ = 0;
      bool failed_ = false;

     public:
      explicit Reader(std::span<const std::byte> bytes)
        : bytes_(bytes) {}

      bool failed() const {
        return failed_;
      }

      size_t remaining() const {
        return bytes_.size() - position_;
      }

      uint16_t u16() {
        if (remaining() < 2) {
          failed_ = true;
          return 0;
        }

        const uint16_t value = static_cast<uint16_t>(static_cast<uint16_t>(bytes_[position_]) | static_cast<uint16_t>(static_cast<uint16_t>(bytes_[position_ + 1]) << 8));

        position_ += 2;

        return value;
      }

      uint32_t u32() {
        const uint32_t low = u16();
        const uint32_t high = u16();

        return low | (high << 16);
      }

      std::span<const std::byte> take(size_t count) {
        if (remaining() < count) {
          failed_ = true;
          return {};
        }

        const std::span<const std::byte> taken = bytes_.subspan(position_, count);

        position_ += count;

        return taken;
      }
    };

    // The terrain draw of a tile is the k-th draw of SplitMix64 from the seed, k being the tile's index minus the tiles
    // near the base before it, which TileMap::generate skips without drawing.
    uint64_t drawsBefore(uint32_t x, uint32_t y) {
      const uint32_t baseX = workloads::S7MapTiles / 2;
      const uint32_t baseY = workloads::S7MapTiles / 2;
      const uint64_t index = static_cast<uint64_t>(y) * workloads::S7MapTiles + x;

      uint64_t skipped = 0;

      for (uint32_t row = baseY - 1; row <= baseY + 1; ++row) {
        if (row < y) {
          skipped += 3;
        } else if (row == y) {
          skipped += std::clamp<int64_t>(static_cast<int64_t>(x) - static_cast<int64_t>(baseX - 1), 0, 3);
        }
      }

      return index - skipped;
    }

    std::vector<uint16_t> buildOpenness(const std::vector<uint16_t>& layers) {
      constexpr int32_t side = static_cast<int32_t>(workloads::S7ChunkTiles);
      constexpr int32_t radius = static_cast<int32_t>(workloads::S7OpennessRadius);

      std::vector<uint16_t> openness(static_cast<size_t>(side) * side);

      for (int32_t row = 0; row < side; ++row) {
        for (int32_t column = 0; column < side; ++column) {
          uint16_t count = 0;

          for (int32_t otherRow = std::max(0, row - radius); otherRow <= std::min(side - 1, row + radius); ++otherRow) {
            for (int32_t otherColumn = std::max(0, column - radius); otherColumn <= std::min(side - 1, column + radius); ++otherColumn) {
              count += layers[static_cast<size_t>(otherRow * side + otherColumn) * LayersPerTile] == 0 ? 1 : 0;
            }
          }

          openness[static_cast<size_t>(row * side + column)] = count;
        }
      }

      return openness;
    }

    bool nearBase(uint32_t x, uint32_t y) {
      const uint32_t base = workloads::S7MapTiles / 2;
      return x + 1 >= base && x <= base + 1 && y + 1 >= base && y <= base + 1;
    }

  }

  ChunkData generateChunk(uint64_t seed, ChunkCoordinate coordinate) {
    ChunkData chunk;
    chunk.layers.reserve(static_cast<size_t>(TilesPerChunk) * LayersPerTile);

    uint64_t state = seed * GoldenGamma ^ (static_cast<uint64_t>(static_cast<uint32_t>(coordinate.x)) << 32 | static_cast<uint32_t>(coordinate.y));

    for (uint32_t row = 0; row < workloads::S7ChunkTiles; ++row) {
      for (uint32_t column = 0; column < workloads::S7ChunkTiles; ++column) {
        const uint32_t tileX = static_cast<uint32_t>(coordinate.x) * workloads::S7ChunkTiles + column;
        const uint32_t tileY = static_cast<uint32_t>(coordinate.y) * workloads::S7ChunkTiles + row;

        bool blocked = false;

        if (!nearBase(tileX, tileY)) {
          uint64_t drawState = seed + drawsBefore(tileX, tileY) * GoldenGamma;

          blocked = chance(drawState, workloads::S7Horde.obstacleRate);
        }

        chunk.layers.push_back(blocked ? 1 : 0);
        chunk.layers.push_back(static_cast<uint16_t>(nextBelow(state, 4)));
        chunk.layers.push_back(static_cast<uint16_t>(nextBelow(state, 8)));
        chunk.layers.push_back(static_cast<uint16_t>(nextBelow(state, 16)));
      }
    }

    const uint32_t depositCount = nextBelow(state, 5);

    for (uint32_t index = 0; index < depositCount; ++index) {
      const uint16_t x = static_cast<uint16_t>(nextBelow(state, workloads::S7ChunkTiles));
      const uint16_t y = static_cast<uint16_t>(nextBelow(state, workloads::S7ChunkTiles));
      const uint16_t kind = static_cast<uint16_t>(nextBelow(state, 3));
      const uint16_t amount = static_cast<uint16_t>(1 + nextBelow(state, 100));

      chunk.deposits.push_back({x, y, kind, amount});
    }

    chunk.openness = buildOpenness(chunk.layers);

    return chunk;
  }

  std::vector<std::byte> encodeChunk(const ChunkData& chunk) {
    std::vector<std::byte> bytes;
    bytes.reserve(chunk.layers.size() * 2 + 4 + chunk.deposits.size() * 8);

    for (const uint16_t value : chunk.layers) {
      appendU16(bytes, value);
    }

    appendU32(bytes, static_cast<uint32_t>(chunk.deposits.size()));

    for (const Deposit& deposit : chunk.deposits) {
      appendU16(bytes, deposit.x);
      appendU16(bytes, deposit.y);
      appendU16(bytes, deposit.kind);
      appendU16(bytes, deposit.amount);
    }

    return bytes;
  }

  std::optional<ChunkData> decodeChunk(std::span<const std::byte> bytes) {
    Reader reader(bytes);

    ChunkData chunk;
    chunk.layers.resize(static_cast<size_t>(TilesPerChunk) * LayersPerTile);

    for (uint16_t& value : chunk.layers) {
      value = reader.u16();
    }

    const uint32_t depositCount = reader.u32();

    if (reader.failed() || reader.remaining() != static_cast<size_t>(depositCount) * 8) {
      return std::nullopt;
    }

    chunk.deposits.reserve(depositCount);

    for (uint32_t index = 0; index < depositCount; ++index) {
      const uint16_t x = reader.u16();
      const uint16_t y = reader.u16();
      const uint16_t kind = reader.u16();
      const uint16_t amount = reader.u16();

      chunk.deposits.push_back({x, y, kind, amount});
    }

    chunk.openness = buildOpenness(chunk.layers);

    return chunk;
  }

  std::string regionPath(ChunkCoordinate coordinate) {
    const int32_t regionX = coordinate.x / static_cast<int32_t>(workloads::S7RegionChunks);
    const int32_t regionY = coordinate.y / static_cast<int32_t>(workloads::S7RegionChunks);

    return "r." + std::to_string(regionX) + "." + std::to_string(regionY) + ".region";
  }

  uint32_t regionEntry(ChunkCoordinate coordinate) {
    const uint32_t column = static_cast<uint32_t>(coordinate.x) % workloads::S7RegionChunks;
    const uint32_t row = static_cast<uint32_t>(coordinate.y) % workloads::S7RegionChunks;

    return row * workloads::S7RegionChunks + column;
  }

  uint32_t regionEntryPosition(uint32_t entry) {
    return RegionHeaderBytes + entry * 8;
  }

  std::optional<RegionEntry> decodeRegionEntry(std::span<const std::byte> bytes) {
    Reader reader(bytes);

    const uint32_t offset = reader.u32();
    const uint32_t size = reader.u32();

    if (reader.failed()) {
      return std::nullopt;
    }

    return RegionEntry{offset, size};
  }

  std::vector<std::byte> encodeRegion(std::span<const std::vector<std::byte>> payloads) {
    std::vector<std::byte> bytes;
    appendU32(bytes, RegionMagic);
    appendU32(bytes, FormatVersion);
    appendU32(bytes, workloads::S7RegionChunks);

    uint32_t offset = RegionHeaderBytes + EntriesPerRegion * 8;

    for (const std::vector<std::byte>& payload : payloads) {
      appendU32(bytes, offset);
      appendU32(bytes, static_cast<uint32_t>(payload.size()));
      offset += static_cast<uint32_t>(payload.size());
    }

    for (const std::vector<std::byte>& payload : payloads) {
      bytes.insert(bytes.end(), payload.begin(), payload.end());
    }

    return bytes;
  }

  std::vector<std::byte> encodeTileset(const TilesetData& tileset) {
    std::vector<std::byte> bytes;
    appendU32(bytes, TilesetMagic);
    appendU32(bytes, static_cast<uint32_t>(tileset.spriteOfTerrain.size()));

    for (const uint16_t sprite : tileset.spriteOfTerrain) {
      appendU16(bytes, sprite);
    }

    appendU32(bytes, static_cast<uint32_t>(tileset.atlasPath.size()));

    for (const char character : tileset.atlasPath) {
      bytes.push_back(static_cast<std::byte>(character));
    }

    return bytes;
  }

  std::optional<TilesetData> decodeTileset(std::span<const std::byte> bytes) {
    Reader reader(bytes);

    if (reader.u32() != TilesetMagic) {
      return std::nullopt;
    }

    const uint32_t terrainCount = reader.u32();

    if (reader.failed() || reader.remaining() < static_cast<size_t>(terrainCount) * 2) {
      return std::nullopt;
    }

    TilesetData tileset;

    for (uint32_t terrain = 0; terrain < terrainCount; ++terrain) {
      tileset.spriteOfTerrain.push_back(reader.u16());
    }

    const uint32_t pathLength = reader.u32();
    const std::span<const std::byte> path = reader.take(pathLength);

    if (reader.failed()) {
      return std::nullopt;
    }

    tileset.atlasPath.assign(reinterpret_cast<const char*>(path.data()), path.size());

    return tileset;
  }

  std::vector<std::byte> encodeAtlas(const AtlasData& atlas) {
    std::vector<std::byte> bytes;
    appendU32(bytes, AtlasMagic);
    appendU32(bytes, static_cast<uint32_t>(atlas.sprites.size()));

    for (const SpriteRectangle& sprite : atlas.sprites) {
      appendU16(bytes, sprite.x);
      appendU16(bytes, sprite.y);
      appendU16(bytes, sprite.width);
      appendU16(bytes, sprite.height);
    }

    bytes.insert(bytes.end(), atlas.bitmap.begin(), atlas.bitmap.end());

    return bytes;
  }

  std::optional<AtlasData> decodeAtlas(std::span<const std::byte> bytes) {
    Reader reader(bytes);

    if (reader.u32() != AtlasMagic) {
      return std::nullopt;
    }

    const uint32_t spriteCount = reader.u32();

    if (reader.failed() || reader.remaining() < static_cast<size_t>(spriteCount) * 8) {
      return std::nullopt;
    }

    AtlasData atlas;

    for (uint32_t sprite = 0; sprite < spriteCount; ++sprite) {
      const uint16_t x = reader.u16();
      const uint16_t y = reader.u16();
      const uint16_t width = reader.u16();
      const uint16_t height = reader.u16();

      atlas.sprites.push_back({x, y, width, height});
    }

    const std::span<const std::byte> bitmap = reader.take(reader.remaining());

    atlas.bitmap.assign(bitmap.begin(), bitmap.end());

    return atlas;
  }

  std::vector<std::byte> makeQuadrantBitmap(uint32_t side) {
    const uint32_t rowBytes = (side * 3 + 3) / 4 * 4;
    const uint32_t pixelBytes = rowBytes * side;

    std::vector<std::byte> bytes;
    bytes.push_back(static_cast<std::byte>('B'));
    bytes.push_back(static_cast<std::byte>('M'));
    appendU32(bytes, BitmapHeaderBytes + pixelBytes);
    appendU32(bytes, 0);
    appendU32(bytes, BitmapHeaderBytes);

    appendU32(bytes, 40);
    appendU32(bytes, side);
    appendU32(bytes, side);
    appendU16(bytes, 1);
    appendU16(bytes, 24);
    appendU32(bytes, 0);
    appendU32(bytes, pixelBytes);
    appendU32(bytes, 2835);
    appendU32(bytes, 2835);
    appendU32(bytes, 0);
    appendU32(bytes, 0);

    constexpr std::byte Colors[4][3] = {
      {std::byte{0x40}, std::byte{0xa0}, std::byte{0x40}},
      {std::byte{0x80}, std::byte{0x80}, std::byte{0x80}},
      {std::byte{0xc0}, std::byte{0x70}, std::byte{0x30}},
      {std::byte{0x30}, std::byte{0x60}, std::byte{0xd0}},
    };

    for (uint32_t row = 0; row < side; ++row) {
      for (uint32_t column = 0; column < side; ++column) {
        const uint32_t rowQuadrant = row >= side / 2 ? 2 : 0;
        const uint32_t columnQuadrant = column >= side / 2 ? 1 : 0;
        const uint32_t quadrant = rowQuadrant + columnQuadrant;

        bytes.insert(bytes.end(), std::begin(Colors[quadrant]), std::end(Colors[quadrant]));
      }

      bytes.insert(bytes.end(), rowBytes - side * 3, std::byte{0});
    }

    return bytes;
  }

}
