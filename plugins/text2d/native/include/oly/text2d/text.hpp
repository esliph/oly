#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "oly/math/vector.hpp"
#include "oly/render2d/triangles.hpp"
#include "oly/text2d/font.hpp"

namespace oly::text2d {

  enum class Align : uint8_t { Left,
                               Center,
                               Right };

  struct TextStyle {
    std::optional<float> size = std::nullopt; // the em in canvas units; Font::pixels with none
    Align align = Align::Left;
    float tracking = 0.0f; // canvas units between two letters
    render2d::Color color{255, 255, 255, 255};
    render2d::Sampling sampling = render2d::Sampling::Linear;
  };

  // The width of the widest line and the number of lines times the line height, in canvas units; an empty text is {0, 0}.
  // A size that is not finite and above 0 stops with OLY_ASSERT.
  math::Vector2 measure(const Font& font, std::string_view text, const TextStyle& style);

}
