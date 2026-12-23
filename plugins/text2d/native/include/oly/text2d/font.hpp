#pragma once

#include <vector>

#include "oly/assets/server.hpp"
#include "oly/math/vector.hpp"
#include "oly/render2d/atlas.hpp"
#include "oly/text2d/schema.generated.hpp"

namespace oly::text2d {

  // In font pixels. offset goes from the pen, on the baseline, to the rectangle's top left. A width of 0 draws nothing.
  struct Glyph {
    render2d::AtlasRectangle rectangle;
    math::Vector2 offset;
    float advance;
  };

  // One size of a TTF file, in font pixels; ascent and descent are distances from the baseline. Its atlas is its dependency 0.
  struct Font {
    float pixels = 0.0f;
    float ascent = 0.0f;
    float descent = 0.0f;
    float lineHeight = 0.0f;
    std::vector<char32_t> codePoints{}; // ascending, parallel to glyphs
    std::vector<Glyph> glyphs{};
    Glyph missing{};

    const Glyph& glyphOf(char32_t codePoint) const noexcept; // missing when it is not in codePoints
  };

  // ".ttf", for the Font and for the Atlas it depends on. The Plugin calls it; a tool or a test with its own AssetServer
  // calls it too, after render2d::registerAtlasLoader when it also loads ".atlas" files.
  void registerFontLoaders(assets::AssetServer& server);

}
