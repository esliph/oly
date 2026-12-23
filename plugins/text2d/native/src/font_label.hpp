#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace oly::text2d {

  struct CodeRange {
    char32_t first;
    char32_t last;

    friend bool operator==(const CodeRange&, const CodeRange&) = default;
  };

  struct FontLabel {
    uint32_t pixels = 0;
    std::vector<CodeRange> ranges; // ascending, neither overlapping nor adjacent
  };

  std::expected<FontLabel, std::string> parseFontLabel(std::string_view label);

}
