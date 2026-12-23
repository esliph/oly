#include "font_label.hpp"

#include <doctest/doctest.h>

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

using oly::text2d::CodeRange;
using oly::text2d::FontLabel;
using oly::text2d::parseFontLabel;

namespace {

  using Ranges = std::vector<CodeRange>;

  FontLabel parsed(std::string_view label) {
    const std::expected<FontLabel, std::string> result = parseFontLabel(label);

    REQUIRE_MESSAGE(result.has_value(), result.error());

    return *result;
  }

}

TEST_CASE("a label with a size alone takes Latin-1") {
  const FontLabel label = parsed("96");

  CHECK(label.pixels == 96);
  CHECK(label.ranges == Ranges{{0x20, 0xFF}});
}

TEST_CASE("written ranges replace Latin-1") {
  CHECK(parsed("20,0020-00FF,0400-04FF").ranges == Ranges{{0x20, 0xFF}, {0x400, 0x4FF}});
  CHECK(parsed("20,20AC").ranges == Ranges{{0x20AC, 0x20AC}});
  CHECK(parsed("20,20ac-20ad").ranges == Ranges{{0x20AC, 0x20AD}});
}

TEST_CASE("overlapping and adjacent ranges merge in order") {
  CHECK(parsed("20,0041-0050,0045-0060").ranges == Ranges{{0x41, 0x60}});
  CHECK(parsed("20,0051-0060,0041-0050").ranges == Ranges{{0x41, 0x60}});
}

TEST_CASE("a malformed label fails and is named") {
  for (const std::string_view label : {"", "0", "513", "+20", "20.5", "a", "20,", "20,,41", "20,41-", "20,0050-0041", "20,110000", "20,00G0", "20, 41"}) {
    CAPTURE(label);

    const std::expected<FontLabel, std::string> result = parseFontLabel(label);

    REQUIRE_FALSE(result.has_value());
    CHECK(result.error() == "the label \"" + std::string(label) + "\" is not a font size from 1 to 512 with optional ranges, such as \"20\" or \"20,0020-00FF\"");
  }
}
