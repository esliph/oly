#pragma once

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace text2d_testing {

  // Relative to the tests folder, where the tests run.
  inline constexpr const char* FontPath = "fonts/Silkscreen-Regular.ttf";

  inline std::vector<std::byte> fontBytes() {
    std::ifstream file(FontPath, std::ios::binary);
    const std::string content{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};

    REQUIRE_FALSE(content.empty());

    std::vector<std::byte> bytes;
    bytes.reserve(content.size());

    for (const char character : content) {
      bytes.push_back(static_cast<std::byte>(character));
    }

    return bytes;
  }

  inline uint32_t readBigEndian32(const std::vector<std::byte>& bytes, size_t offset) {
    uint32_t value = 0;

    for (size_t byte = 0; byte < 4; ++byte) {
      value = value << 8 | static_cast<uint32_t>(bytes[offset + byte]);
    }

    return value;
  }

  // The test font with its character map replaced by one where 'A' and 'B' are the same glyph, the one of its 'A'.
  inline std::vector<std::byte> fontBytesWithSharedGlyph() {
    constexpr uint16_t GlyphOfA = 1;
    constexpr uint32_t CmapTag = 0x636D6170;

    std::vector<std::byte> bytes = fontBytes();
    const uint16_t cmap[] = {
      0,
      1,
      3,
      1,
      0,
      12, // header and the one record: Windows, Unicode BMP, subtable at 12
      4,
      40,
      0, // format 4, its length and language
      6,
      4,
      1,
      2, // three segments
      0x41,
      0x42,
      0xFFFF,
      0, // end codes and padding
      0x41,
      0x42,
      0xFFFF, // start codes
      static_cast<uint16_t>(GlyphOfA - 0x41),
      static_cast<uint16_t>(GlyphOfA - 0x42),
      1,
      0,
      0,
      0, // no glyph array
    };
    const size_t tableCount = readBigEndian32(bytes, 4) >> 16;

    for (size_t table = 0; table < tableCount; ++table) {
      const size_t entry = 12 + table * 16;

      if (readBigEndian32(bytes, entry) != CmapTag) {
        continue;
      }

      size_t offset = readBigEndian32(bytes, entry + 8);

      for (const uint16_t value : cmap) {
        bytes[offset++] = static_cast<std::byte>(value >> 8);
        bytes[offset++] = static_cast<std::byte>(value & 0xFF);
      }
    }

    return bytes;
  }

}
