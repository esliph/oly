#include "oly/native_host/detail/distribution.hpp"

#include <doctest/doctest.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>

#include "oly/assets/file_source.hpp"

using oly::native_host::detail::distributionConfig;
using oly::native_host::detail::executableFolder;

namespace {

  std::filesystem::path pathOf(const std::string& utf8) {
    return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
  }

}

TEST_CASE("distributionConfig resolves a relative assetRoot against the executable's folder") {
  const std::filesystem::path folder = std::filesystem::path("some") / "game";

  const oly::app::EngineConfig config = distributionConfig({.assetRoot = "assets"}, folder);

  CHECK(pathOf(config.assetRoot) == folder / "assets");
}

TEST_CASE("distributionConfig keeps an absolute assetRoot") {
  const std::filesystem::path absolute = std::filesystem::temp_directory_path() / "elsewhere";

  const oly::app::EngineConfig config = distributionConfig({.assetRoot = absolute.string()}, std::filesystem::path("some") / "game");

  CHECK(pathOf(config.assetRoot) == absolute);
}

TEST_CASE("distributionConfig turns hot reload off and keeps the other settings") {
  const oly::app::EngineConfig config = distributionConfig({.threadCount = 3, .assetPollMilliseconds = 250}, std::filesystem::path("some"));

  CHECK(config.assetPollMilliseconds == 0);
  CHECK(config.threadCount == 3);
}

TEST_CASE("distributionConfig keeps the assetRoot when the executable's folder is unknown") {
  const oly::app::EngineConfig config = distributionConfig({.assetRoot = "assets"}, std::filesystem::path());

  CHECK(config.assetRoot == "assets");
  CHECK(config.assetPollMilliseconds == 0);
}

TEST_CASE("a FileSource reads under a folder with accents and spaces") {
  const std::filesystem::path folder = std::filesystem::temp_directory_path() / u8"Usuários" / u8"João jogo";

  std::filesystem::remove_all(folder.parent_path());
  std::filesystem::create_directories(folder / "assets");
  std::ofstream(folder / "assets" / "greeting.txt", std::ios::binary) << "oi";

  const oly::app::EngineConfig config = distributionConfig({.assetRoot = "assets"}, folder);
  oly::assets::FileSource source(pathOf(config.assetRoot));

  const auto bytes = source.read("greeting.txt", 0, 2);

  CHECK(bytes.has_value());
  CHECK(bytes.value().size() == 2);
  CHECK(static_cast<char>(bytes.value()[0]) == 'o');

  std::filesystem::remove_all(folder.parent_path());
}

TEST_CASE("executableFolder is the folder of the running executable") {
  const std::filesystem::path folder = executableFolder();

  CHECK(folder.is_absolute());
  CHECK(std::filesystem::is_directory(folder));
}
