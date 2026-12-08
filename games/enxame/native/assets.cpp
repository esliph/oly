#include "assets.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_surface.h>

#include <charconv>
#include <cstddef>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "s7_streaming.hpp"

namespace enxame {
  namespace {
    struct SurfaceDestroyer {
      void operator()(SDL_Surface* surface) const {
        SDL_DestroySurface(surface);
      }
    };

    using Surface = std::unique_ptr<SDL_Surface, SurfaceDestroyer>;

    bool failWithSdlError(oly::assets::LoadContext& context, const char* operation) {
      context.fail(std::string(operation) + ": " + SDL_GetError());

      return false;
    }

    bool decodePixels(oly::assets::LoadContext& context, std::span<const std::byte> bitmap, game::Atlas& atlas) {
      const Surface loaded(SDL_LoadBMP_IO(SDL_IOFromConstMem(bitmap.data(), bitmap.size()), true));

      if (!loaded) {
        return failWithSdlError(context, "the atlas bitmap does not load");
      }

      const Surface converted(SDL_ConvertSurface(loaded.get(), SDL_PIXELFORMAT_RGBA32));

      if (!converted) {
        return failWithSdlError(context, "the atlas bitmap does not convert to RGBA8");
      }

      const size_t rowBytes = static_cast<size_t>(converted->w) * 4;
      atlas.width = static_cast<uint32_t>(converted->w);
      atlas.height = static_cast<uint32_t>(converted->h);
      atlas.pixels.resize(rowBytes * atlas.height);

      for (uint32_t row = 0; row < atlas.height; ++row) {
        std::memcpy(atlas.pixels.data() + row * rowBytes, static_cast<const uint8_t*>(converted->pixels) + static_cast<size_t>(row) * converted->pitch, rowBytes);
      }

      return true;
    }

    bool loadAtlas(oly::assets::LoadContext& context, game::Atlas& atlas) {
      std::vector<std::byte> bytes;

      if (!context.readAll(bytes)) {
        return false;
      }

      std::optional<AtlasData> data = decodeAtlas(bytes);

      if (!data) {
        context.fail("the atlas is truncated or malformed");

        return false;
      }

      atlas.sprites = std::move(data->sprites);

      return decodePixels(context, data->bitmap, atlas);
    }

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
      context.dependOn<game::Atlas>(data->atlasPath);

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
    server.registerLoader<game::Atlas>(".atlas", &loadAtlas);
    server.registerLoader<game::Tileset>(".tileset", &loadTileset);
    server.registerLoader<game::Chunk>(".region", &loadChunk);
  }
}
