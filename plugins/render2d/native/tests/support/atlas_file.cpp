#include "atlas_file.hpp"

#include <SDL3/SDL.h>

#include <cstring>
#include <stdexcept>

namespace render2d_testing {

  namespace {

    constexpr uint32_t AtlasMagic = 0x41584E45;

    void appendU16(std::vector<std::byte>& bytes, uint16_t value) {
      bytes.push_back(static_cast<std::byte>(value & 0xFF));
      bytes.push_back(static_cast<std::byte>(value >> 8));
    }

    void appendU32(std::vector<std::byte>& bytes, uint32_t value) {
      appendU16(bytes, static_cast<uint16_t>(value & 0xFFFF));
      appendU16(bytes, static_cast<uint16_t>(value >> 16));
    }

    std::vector<std::byte> bitmapOf(uint32_t width, uint32_t height, std::span<const Rgba> pixels) {
      SDL_Surface* surface = SDL_CreateSurface(static_cast<int>(width), static_cast<int>(height), SDL_PIXELFORMAT_RGBA32);

      for (uint32_t row = 0; row < height; ++row) {
        std::memcpy(static_cast<uint8_t*>(surface->pixels) + row * static_cast<size_t>(surface->pitch), pixels.data() + row * width, width * sizeof(Rgba));
      }

      SDL_IOStream* stream = SDL_IOFromDynamicMem();
      const bool saved = SDL_SaveBMP_IO(surface, stream, false);

      SDL_DestroySurface(surface);

      if (!saved) {
        SDL_CloseIO(stream);
        throw std::runtime_error(SDL_GetError());
      }

      const SDL_PropertiesID properties = SDL_GetIOProperties(stream);
      const auto* data = static_cast<const std::byte*>(SDL_GetPointerProperty(properties, SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, nullptr));
      std::vector<std::byte> bitmap(data, data + SDL_GetIOSize(stream));

      SDL_CloseIO(stream);

      return bitmap;
    }

  }

  std::vector<std::byte> makeAtlasFile(std::span<const oly::render2d::AtlasRectangle> rectangles, uint32_t width, uint32_t height, Rgba fill) {
    const std::vector<Rgba> pixels(static_cast<size_t>(width) * height, fill);

    return makeAtlasFile(rectangles, width, height, pixels);
  }

  std::vector<std::byte> makeAtlasFile(std::span<const oly::render2d::AtlasRectangle> rectangles, uint32_t width, uint32_t height, std::span<const Rgba> pixels) {
    std::vector<std::byte> file;
    appendU32(file, AtlasMagic);
    appendU32(file, static_cast<uint32_t>(rectangles.size()));

    for (const oly::render2d::AtlasRectangle& rectangle : rectangles) {
      appendU16(file, rectangle.x);
      appendU16(file, rectangle.y);
      appendU16(file, rectangle.width);
      appendU16(file, rectangle.height);
    }

    const std::vector<std::byte> bitmap = bitmapOf(width, height, pixels);

    file.insert(file.end(), bitmap.begin(), bitmap.end());

    return file;
  }

}
