#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "oly/render2d/atlas.hpp"
#include "rgba.hpp"

namespace render2d_testing {

  // The bytes of an ".atlas" file: the rectangles, then a width x height bitmap filled with one color.
  std::vector<std::byte> makeAtlasFile(std::span<const oly::render2d::AtlasRectangle> rectangles, uint32_t width, uint32_t height, Rgba fill);

  // As above, with the pixels of the bitmap given row by row.
  std::vector<std::byte> makeAtlasFile(std::span<const oly::render2d::AtlasRectangle> rectangles, uint32_t width, uint32_t height, std::span<const Rgba> pixels);

}
