#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "oly/render2d/atlas.hpp"
#include "oly/text2d/font.hpp"

namespace oly::text2d {

  // What the two loaders of one file share: the metrics and where each glyph goes in the atlas. It has no state, so both
  // get the same rectangles from the same bytes and label.
  struct FontPlan {
    Font font;
    std::vector<int> glyphIndices; // in the file, parallel to font.codePoints
    uint32_t atlasWidth = 0;
    uint32_t atlasHeight = 0;
  };

  std::expected<FontPlan, std::string> planFont(std::span<const std::byte> bytes, std::string_view label);

  // Fills the size and the pixels of the atlas of a plan of these same bytes.
  void bakePixels(std::span<const std::byte> bytes, const FontPlan& plan, render2d::Atlas& atlas);

}
