#include "assets.hpp"

#include <charconv>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <utility>

#include "oly/render2d/atlas.hpp"
#include "s7_streaming.hpp"

namespace enxame {

  namespace {

    std::expected<void, std::string> loadTileset(oly::assets::LoadContext& context, game::Tileset& tileset) {
      const auto bytes = context.readAll();

      if (!bytes) {
        return std::unexpected(bytes.error());
      }

      std::optional<TilesetData> data = decodeTileset(*bytes);

      if (!data) {
        return std::unexpected("the tileset is truncated or malformed");
      }

      tileset.sprites = std::move(data->spriteOfTerrain);
      context.dependOn<oly::render2d::Atlas>(data->atlasPath);

      return {};
    }

    std::optional<uint32_t> entryOfLabel(std::string_view label) {
      uint32_t entry = 0;
      const auto [end, error] = std::from_chars(label.data(), label.data() + label.size(), entry);
      const bool isInvalid = label.empty() || error != std::errc() || end != label.data() + label.size() || entry >= workloads::S7RegionChunks * workloads::S7RegionChunks;

      if (isInvalid) {
        return std::nullopt;
      }

      return entry;
    }

    std::expected<void, std::string> loadChunk(oly::assets::LoadContext& context, game::Chunk& chunk) {
      const std::optional<uint32_t> entry = entryOfLabel(context.label());

      if (!entry) {
        return std::unexpected("a chunk path ends in #<entry>, the chunk's index in its region, below " + std::to_string(workloads::S7RegionChunks * workloads::S7RegionChunks));
      }

      const auto entryBytes = context.read(regionEntryPosition(*entry), 8);

      if (!entryBytes) {
        return std::unexpected(entryBytes.error());
      }

      const std::optional<RegionEntry> region = decodeRegionEntry(*entryBytes);

      if (!region) {
        return std::unexpected("bad index entry " + std::to_string(*entry));
      }

      const auto payload = context.read(region->offset, region->size);

      if (!payload) {
        return std::unexpected(payload.error());
      }

      std::optional<ChunkData> data = decodeChunk(*payload);

      if (!data) {
        return std::unexpected("the payload of entry " + std::to_string(*entry) + " is truncated or malformed");
      }

      chunk.layers = std::move(data->layers);
      chunk.deposits = std::move(data->deposits);
      chunk.openness = std::move(data->openness);
      context.dependOn<game::Tileset>(TilesetPath);

      return {};
    }

  }

  void registerAssetLoaders(oly::assets::AssetServer& server) {
    server.registerLoader<game::Tileset>(".tileset", &loadTileset);
    server.registerLoader<game::Chunk>(".region", &loadChunk);
  }

}
