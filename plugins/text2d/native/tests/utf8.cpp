#include "utf8.hpp"

#include <doctest/doctest.h>

#include <string_view>
#include <vector>

using oly::text2d::decodeNext;
using oly::text2d::InvalidCodePoint;

namespace {

  using CodePoints = std::vector<char32_t>;

  CodePoints decoded(std::string_view text) {
    CodePoints codePoints;

    while (!text.empty()) {
      codePoints.push_back(decodeNext(text));
    }

    return codePoints;
  }

}

TEST_CASE("sequences of one to four bytes give one code point each") {
  CHECK(decoded("A") == CodePoints{0x41});
  CHECK(decoded("\xC3\x87") == CodePoints{0xC7});
  CHECK(decoded("\xE2\x82\xAC") == CodePoints{0x20AC});
  CHECK(decoded("\xF0\x9F\x98\x80") == CodePoints{0x1F600});
}

TEST_CASE("an invalid sequence gives one mark per byte") {
  CHECK(decoded("\xE2\x82") == CodePoints(2, InvalidCodePoint));
  CHECK(decoded("\x80") == CodePoints(1, InvalidCodePoint));
  CHECK(decoded("\xC0\x80") == CodePoints(2, InvalidCodePoint));
  CHECK(decoded("\xED\xA0\x80") == CodePoints(3, InvalidCodePoint));
  CHECK(decoded("\xF5") == CodePoints(1, InvalidCodePoint));
  CHECK(decoded("\xE2\x82\x41") == CodePoints{InvalidCodePoint, InvalidCodePoint, 0x41});
}
