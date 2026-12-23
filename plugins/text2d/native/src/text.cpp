#include "oly/text2d/text.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "line.hpp"
#include "oly/core/assert.hpp"
#include "utf8.hpp"

namespace oly::text2d {

  float lineWidth(const Font& font, std::string_view line, float scale, float tracking) noexcept {
    float width = 0.0f;
    size_t letterCount = 0;

    while (!line.empty()) {
      width += font.glyphOf(decodeNext(line)).advance * scale;
      ++letterCount;
    }

    return letterCount == 0 ? width : width + tracking * static_cast<float>(letterCount - 1);
  }

  math::Vector2 measure(const Font& font, std::string_view text, const TextStyle& style) {
    const float size = style.size.value_or(font.pixels);

    OLY_ASSERT(std::isfinite(size) && size > 0.0f, "measure: size={} is not a finite size above 0", size);

    if (text.empty()) {
      return {0.0f, 0.0f};
    }

    const float scale = size / font.pixels;
    float width = 0.0f;
    size_t lineCount = 0;
    size_t lineEnd = 0;

    do {
      lineEnd = text.find('\n');
      width = std::max(width, lineWidth(font, text.substr(0, lineEnd), scale, style.tracking));
      ++lineCount;
      text.remove_prefix(lineEnd == std::string_view::npos ? text.size() : lineEnd + 1);
    } while (lineEnd != std::string_view::npos);

    return {width, static_cast<float>(lineCount) * font.lineHeight * scale};
  }

}
