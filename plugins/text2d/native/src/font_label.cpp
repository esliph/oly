#include "font_label.hpp"

#include <algorithm>
#include <charconv>
#include <optional>
#include <system_error>

namespace oly::text2d {

  namespace {

    constexpr uint32_t MaximumPixels = 512;
    constexpr uint32_t MaximumCodePoint = 0x10FFFF;
    constexpr CodeRange Latin1{0x20, 0xFF};

    std::optional<uint32_t> parseNumber(std::string_view text, int base, uint32_t maximum) {
      uint32_t value = 0;
      const char* end = text.data() + text.size();
      const std::from_chars_result result = std::from_chars(text.data(), end, value, base);

      if (result.ec != std::errc{} || result.ptr != end || value > maximum) {
        return std::nullopt;
      }

      return value;
    }

    // "first-last" in hexadecimal, or a single code point.
    std::optional<CodeRange> parseRange(std::string_view text) {
      const size_t dash = text.find('-');
      const std::optional<uint32_t> first = parseNumber(text.substr(0, dash), 16, MaximumCodePoint);
      const std::optional<uint32_t> last = dash == std::string_view::npos ? first : parseNumber(text.substr(dash + 1), 16, MaximumCodePoint);

      if (!first || !last || *first > *last) {
        return std::nullopt;
      }

      return CodeRange{static_cast<char32_t>(*first), static_cast<char32_t>(*last)};
    }

    std::vector<CodeRange> merged(std::vector<CodeRange> ranges) {
      std::ranges::sort(ranges, {}, &CodeRange::first);

      std::vector<CodeRange> result;

      for (const CodeRange& range : ranges) {
        if (!result.empty() && range.first <= result.back().last + 1) {
          result.back().last = std::max(result.back().last, range.last);
        } else {
          result.push_back(range);
        }
      }

      return result;
    }

  }

  std::expected<FontLabel, std::string> parseFontLabel(std::string_view label) {
    const auto malformed = [&] {
      return std::unexpected("the label \"" + std::string(label) + "\" is not a font size from 1 to 512 with optional ranges, such as \"20\" or \"20,0020-00FF\"");
    };

    size_t comma = label.find(',');
    const std::optional<uint32_t> pixels = parseNumber(label.substr(0, comma), 10, MaximumPixels);

    if (!pixels || *pixels == 0) {
      return malformed();
    }

    std::vector<CodeRange> ranges;

    while (comma != std::string_view::npos) {
      const size_t start = comma + 1;
      comma = label.find(',', start);

      const size_t length = comma == std::string_view::npos ? comma : comma - start;
      const std::optional<CodeRange> range = parseRange(label.substr(start, length));

      if (!range) {
        return malformed();
      }

      ranges.push_back(*range);
    }

    if (ranges.empty()) {
      ranges.push_back(Latin1);
    }

    return FontLabel{*pixels, merged(std::move(ranges))};
  }

}
