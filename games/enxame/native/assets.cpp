#include "assets.hpp"

#include <charconv>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>

#include "oly/render2d/atlas.hpp"
#include "s7_streaming.hpp"

namespace enxame {
  namespace {
    bool loadTileset(oly::assets::LoadContext& context, game::Tileset& tileset) {
      std::vector<std::byte> bytes;

      if (!context.readAll(bytes)) {
        return false;
      }

      std::optional<TilesetData> data = decodeTileset(bytes);

      if (!data) {
        context.fail("the tileset is truncated or malformed");

        return false;
      }

      tileset.sprites = std::move(data->spriteOfTerrain);
      context.dependOn<oly::render2d::Atlas>(data->atlasPath);

      return true;
    }

    std::optional<uint32_t> entryOfLabel(std::string_view label) {
      uint32_t entry = 0;
      const auto [end, error] = std::from_chars(label.data(), label.data() + label.size(), entry);

      if (label.empty() || error != std::errc() || end != label.data() + label.size() || entry >= workloads::S7RegionChunks * workloads::S7RegionChunks) {
        return std::nullopt;
      }

      return entry;
    }

    bool loadChunk(oly::assets::LoadContext& context, game::Chunk& chunk) {
      const std::optional<uint32_t> entry = entryOfLabel(context.label());

      if (!entry) {
        context.fail("a chunk path ends in #<entry>, the chunk's index in its region, below " + std::to_string(workloads::S7RegionChunks * workloads::S7RegionChunks));

        return false;
      }

      std::vector<std::byte> bytes;

      if (!context.read(regionEntryPosition(*entry), 8, bytes)) {
        return false;
      }

      const std::optional<RegionEntry> region = decodeRegionEntry(bytes);

      if (!region) {
        context.fail("bad index entry " + std::to_string(*entry));

        return false;
      }

      if (!context.read(region->offset, region->size, bytes)) {
        return false;
      }

      std::optional<ChunkData> data = decodeChunk(bytes);

      if (!data) {
        context.fail("the payload of entry " + std::to_string(*entry) + " is truncated or malformed");

        return false;
      }

      chunk.layers = std::move(data->layers);
      chunk.deposits = std::move(data->deposits);
      chunk.openness = std::move(data->openness);
      context.dependOn<game::Tileset>(TilesetPath);

      return true;
    }
  }

  void registerAssetLoaders(oly::assets::AssetServer& server) {
    server.registerLoader<game::Tileset>(".tileset", &loadTileset);
    server.registerLoader<game::Chunk>(".region", &loadChunk);
  }
}
