#pragma once

#include <cstdint>
#include <vector>

#include "oly/assets/server.hpp"
#include "oly/render2d/schema.generated.hpp"

namespace oly::render2d {

  struct AtlasRectangle {
    uint16_t x;
    uint16_t y;
    uint16_t width;
    uint16_t height;

    friend bool operator==(const AtlasRectangle&, const AtlasRectangle&) = default;
  };

  // pixels is RGBA8, row-major, width * height * 4 bytes. Each load, a hot reload included, takes a new revision from a
  // process-wide counter, so a revision names one loaded content.
  struct Atlas {
    std::vector<AtlasRectangle> rectangles;
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> pixels;
    uint64_t revision = 0;
  };

  // For a loader that builds an Atlas: a new value of the process-wide counter at each call, from any thread.
  uint64_t nextAtlasRevision() noexcept;

  // ".atlas". The Plugin calls it; a tool or a test with its own AssetServer calls it too.
  void registerAtlasLoader(assets::AssetServer& server);

}
