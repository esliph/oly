#include <doctest/doctest.h>

#include <string_view>

#include "oly/text2d/font.hpp"
#include "oly/text2d/text.hpp"

using oly::math::Vector2;
using oly::text2d::Font;
using oly::text2d::measure;
using oly::text2d::TextStyle;

namespace {

  Font handMadeFont() {
    return {
      .pixels = 10.0f,
      .lineHeight = 12.0f,
      .codePoints = {U'A', U'B'},
      .glyphs = {{{}, {0.0f, 0.0f}, 6.0f}, {{}, {0.0f, 0.0f}, 8.0f}},
      .missing = {{}, {0.0f, 0.0f}, 5.0f},
    };
  }

  void checkMeasure(std::string_view text, const TextStyle& style, Vector2 expected) {
    CAPTURE(text);

    const Vector2 size = measure(handMadeFont(), text, style);

    CHECK(size.x == expected.x);
    CHECK(size.y == expected.y);
  }

}

TEST_CASE("a line is its advances, scaled by the size") {
  checkMeasure("AB", {}, {14.0f, 12.0f});
  checkMeasure("AB", {.size = 20.0f}, {28.0f, 24.0f});
}

TEST_CASE("tracking goes between two letters, in canvas units") {
  checkMeasure("AB", {.tracking = 2.0f}, {16.0f, 12.0f});
  checkMeasure("AB", {.size = 20.0f, .tracking = 2.0f}, {30.0f, 24.0f});
}

TEST_CASE("the size is the widest line by the number of lines") {
  checkMeasure("AB\nA", {}, {14.0f, 24.0f});
  checkMeasure("A\n", {}, {6.0f, 24.0f});
  checkMeasure("\n", {}, {0.0f, 24.0f});
  checkMeasure("", {}, {0.0f, 0.0f});
}

TEST_CASE("a control character or an invalid byte is as wide as the box") {
  checkMeasure("A\r\nB", {}, {11.0f, 24.0f});
  checkMeasure("\t", {}, {5.0f, 12.0f});
  checkMeasure("\x80", {}, {5.0f, 12.0f});
}
