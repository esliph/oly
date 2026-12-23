#include "oly/render2d/atlas.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_surface.h>

#include <atomic>
#include <cstddef>
#include <cstring>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "oly/assets/loader.hpp"

namespace oly::render2d {

  namespace {

    // The bytes 45 4E 58 41, read as a little-endian u32.
    constexpr uint32_t AtlasMagic = 0x41584E45;
    constexpr size_t HeaderBytes = 8;
    constexpr size_t RectangleBytes = 8;

    struct SurfaceDestroyer {
      static void operator()(SDL_Surface* surface) {
        SDL_DestroySurface(surface);
      }
    };

    using Surface = std::unique_ptr<SDL_Surface, SurfaceDestroyer>;

    uint32_t readU32(std::span<const std::byte> bytes, size_t offset) {
      uint32_t value = 0;

      for (size_t byte = 0; byte < 4; ++byte) {
        value |= static_cast<uint32_t>(bytes[offset + byte]) << (8 * byte);
      }

      return value;
    }

    uint16_t readU16(std::span<const std::byte> bytes, size_t offset) {
      return static_cast<uint16_t>(static_cast<uint32_t>(bytes[offset]) | static_cast<uint32_t>(bytes[offset + 1]) << 8);
    }

    std::unexpected<std::string> sdlError(const char* operation) {
      return std::unexpected(std::string(operation) + ": " + SDL_GetError());
    }

    // Returns the offset of the bitmap, which follows the rectangles.
    std::expected<size_t, std::string> readRectangles(std::span<const std::byte> bytes, Atlas& atlas) {
      if (bytes.size() < HeaderBytes || readU32(bytes, 0) != AtlasMagic) {
        return std::unexpected("the atlas is truncated or malformed");
      }

      const uint32_t count = readU32(bytes, 4);

      if ((bytes.size() - HeaderBytes) / RectangleBytes < count) {
        return std::unexpected("the atlas is truncated or malformed");
      }

      atlas.rectangles.reserve(count);

      for (uint32_t index = 0; index < count; ++index) {
        const size_t offset = HeaderBytes + static_cast<size_t>(index) * RectangleBytes;

        atlas.rectangles.push_back({readU16(bytes, offset), readU16(bytes, offset + 2), readU16(bytes, offset + 4), readU16(bytes, offset + 6)});
      }

      return HeaderBytes + static_cast<size_t>(count) * RectangleBytes;
    }

    std::expected<void, std::string> decodePixels(std::span<const std::byte> bitmap, Atlas& atlas) {
      const Surface loaded(SDL_LoadBMP_IO(SDL_IOFromConstMem(bitmap.data(), bitmap.size()), true));

      if (!loaded) {
        return sdlError("the atlas bitmap does not load");
      }

      const Surface converted(SDL_ConvertSurface(loaded.get(), SDL_PIXELFORMAT_RGBA32));

      if (!converted) {
        return sdlError("the atlas bitmap does not convert to RGBA8");
      }

      const size_t rowBytes = static_cast<size_t>(converted->w) * 4;

      atlas.width = static_cast<uint32_t>(converted->w);
      atlas.height = static_cast<uint32_t>(converted->h);
      atlas.pixels.resize(rowBytes * atlas.height);

      for (uint32_t row = 0; row < atlas.height; ++row) {
        uint8_t* destination = atlas.pixels.data() + row * rowBytes;
        const uint8_t* source = static_cast<const uint8_t*>(converted->pixels) + static_cast<size_t>(row) * converted->pitch;

        std::memcpy(destination, source, rowBytes);
      }

      return {};
    }

    std::expected<void, std::string> loadAtlas(assets::LoadContext& context, Atlas& atlas) {
      const auto bytes = context.readAll();

      if (!bytes) {
        return std::unexpected(bytes.error());
      }

      const std::expected<size_t, std::string> bitmapOffset = readRectangles(*bytes, atlas);

      if (!bitmapOffset) {
        return std::unexpected(bitmapOffset.error());
      }

      const std::span<const std::byte> bitmap = std::span<const std::byte>(*bytes).subspan(*bitmapOffset);
      const std::expected<void, std::string> decoded = decodePixels(bitmap, atlas);

      if (!decoded) {
        return decoded;
      }

      atlas.revision = nextAtlasRevision();

      return {};
    }

  }

  uint64_t nextAtlasRevision() noexcept {
    static std::atomic<uint64_t> revisions{0};

    return ++revisions;
  }

  void registerAtlasLoader(assets::AssetServer& server) {
    server.registerLoader<Atlas>(".atlas", &loadAtlas);
  }

}
