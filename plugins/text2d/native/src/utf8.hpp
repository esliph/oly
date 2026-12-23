#pragma once

#include <string_view>

namespace oly::text2d {

  // Above the last code point, so no font holds it and it draws the box.
  inline constexpr char32_t InvalidCodePoint = 0x110000;

  // Takes the first code point out of a text that is not empty. A byte that starts no valid sequence is taken alone, as
  // InvalidCodePoint.
  char32_t decodeNext(std::string_view& text) noexcept;

}
