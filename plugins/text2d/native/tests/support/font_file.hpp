#pragma once

#include <doctest/doctest.h>

#include <cstddef>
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

}
