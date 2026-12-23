#pragma once

#include <string_view>

#include "oly/text2d/font.hpp"

namespace oly::text2d {

  // In canvas units, for a line with no '\n': measure and Writer both take it, so they agree.
  float lineWidth(const Font& font, std::string_view line, float scale, float tracking) noexcept;

}
