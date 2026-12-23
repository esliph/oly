#pragma once

#include <filesystem>
#include <string>

namespace oly::recorder::detail {

  // UTF-8 on every platform: path::string() on Windows uses the code page, which cannot hold every name.
  inline std::string pathText(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();

    return {text.begin(), text.end()};
  }

}
