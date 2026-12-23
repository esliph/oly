#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include "oly/assets/handle.hpp"
#include "oly/assets/memory_source.hpp"

#if !defined(__EMSCRIPTEN__)
#include <chrono>
#include <filesystem>
#include <fstream>

#include "oly/assets/file_source.hpp"
#endif

namespace {

  std::vector<std::byte> bytesOf(const std::string& text) {
    std::vector<std::byte> bytes;

    for (const char character : text) {
      bytes.push_back(static_cast<std::byte>(character));
    }

    return bytes;
  }

}

TEST_CASE("a handle stays a plain value") {
  static_assert(std::is_trivially_copyable_v<oly::assets::Handle<struct Opaque>>);
  static_assert(sizeof(oly::assets::Handle<struct Opaque>) == 8 && alignof(oly::assets::Handle<struct Opaque>) == 4);

  CHECK(oly::assets::Handle<struct Opaque>{}.isNull());
}

TEST_CASE("a handle is null only when its slot and generation are 0, and typed keeps both") {
  const oly::assets::UntypedHandle untyped{3, 2};

  const oly::assets::Handle<struct Opaque> handle = oly::assets::typed<Opaque>(untyped);

  CHECK_FALSE(untyped.isNull());
  CHECK(oly::assets::UntypedHandle{}.isNull());

  CHECK(handle.untyped == untyped);
  CHECK(handle == oly::assets::typed<Opaque>(oly::assets::UntypedHandle{3, 2}));
  CHECK_FALSE(handle == oly::assets::typed<Opaque>(oly::assets::UntypedHandle{3, 3}));
}

TEST_CASE("the memory source reads a range and bumps the stamp on write") {
  oly::assets::MemorySource source;

  source.write("a.txt", bytesOf("hello"));

  const std::optional<uint64_t> before = source.modificationStamp("a.txt");

  const std::expected<std::vector<std::byte>, std::string> read = source.read("a.txt", 1, 3);

  source.write("a.txt", bytesOf("world"));

  REQUIRE(read.has_value());
  CHECK(*read == bytesOf("ell"));

  CHECK(source.modificationStamp("a.txt") != before);
}

TEST_CASE("the memory source reads the whole file") {
  oly::assets::MemorySource source;

  source.write("a.txt", bytesOf("hello"));

  const std::expected<std::vector<std::byte>, std::string> read = source.read("a.txt", 0, oly::assets::AssetSource::WholeFile);

  REQUIRE(read.has_value());
  CHECK(*read == bytesOf("hello"));
}

TEST_CASE("the memory source fails on a missing path, naming it, and gives it no stamp") {
  oly::assets::MemorySource source;

  const std::expected<std::vector<std::byte>, std::string> read = source.read("missing.txt", 0, oly::assets::AssetSource::WholeFile);

  REQUIRE_FALSE(read.has_value());
  CHECK(read.error().contains("missing.txt"));
  CHECK_FALSE(source.modificationStamp("missing.txt").has_value());
}

TEST_CASE("the memory source fails on a range past the end") {
  oly::assets::MemorySource source;

  source.write("a.txt", bytesOf("hello"));

  const std::expected<std::vector<std::byte>, std::string> pastEnd = source.read("a.txt", 3, 3);
  const std::expected<std::vector<std::byte>, std::string> offsetPastEnd = source.read("a.txt", 6, 0);

  REQUIRE_FALSE(pastEnd.has_value());
  REQUIRE_FALSE(offsetPastEnd.has_value());
  CHECK(offsetPastEnd.error().contains("a.txt"));
}

TEST_CASE("the memory source forgets a removed path") {
  oly::assets::MemorySource source;

  source.write("a.txt", bytesOf("hello"));

  source.remove("a.txt");

  CHECK_FALSE(source.modificationStamp("a.txt").has_value());
  CHECK_FALSE(source.read("a.txt", 0, oly::assets::AssetSource::WholeFile).has_value());
}

#if !defined(__EMSCRIPTEN__)
namespace {

  // Two runs of the suite at once, such as the asan and tsan presets, must not share a directory.
  std::filesystem::path uniquePath() {
    static uint32_t counter = 0;
    const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();

    return std::filesystem::temp_directory_path() / ("oly_assets_file_source_test_" + std::to_string(ticks) + "_" + std::to_string(counter++));
  }

  struct TemporaryRoot {
    std::filesystem::path path;

    TemporaryRoot()
      : path(uniquePath()) {
      std::filesystem::remove_all(path);
      std::filesystem::create_directories(path);
    }

    ~TemporaryRoot() {
      std::error_code ignored;

      std::filesystem::remove_all(path, ignored);
    }
  };

  void writeFile(const std::filesystem::path& path, const std::string& text) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);

    file << text;
  }

}

TEST_CASE("the file source reads a range of a file under its root") {
  TemporaryRoot root;

  writeFile(root.path / "a.txt", "hello");

  oly::assets::FileSource source(root.path);

  const std::expected<std::vector<std::byte>, std::string> range = source.read("a.txt", 1, 3);
  const std::expected<std::vector<std::byte>, std::string> whole = source.read("a.txt", 0, oly::assets::AssetSource::WholeFile);

  REQUIRE(range.has_value());
  CHECK(*range == bytesOf("ell"));

  REQUIRE(whole.has_value());
  CHECK(*whole == bytesOf("hello"));
}

TEST_CASE("the file source fails on a missing file, naming it, and on a range past the end") {
  TemporaryRoot root;

  writeFile(root.path / "a.txt", "hello");

  oly::assets::FileSource source(root.path);

  const std::expected<std::vector<std::byte>, std::string> missing = source.read("missing.txt", 0, oly::assets::AssetSource::WholeFile);
  const std::expected<std::vector<std::byte>, std::string> pastEnd = source.read("a.txt", 3, 3);

  REQUIRE_FALSE(missing.has_value());
  CHECK(missing.error().contains("missing.txt"));
  CHECK_FALSE(source.modificationStamp("missing.txt").has_value());

  REQUIRE_FALSE(pastEnd.has_value());
  CHECK(pastEnd.error().contains("a.txt"));
}

TEST_CASE("the file source's stamp changes when the file is rewritten with a later time") {
  TemporaryRoot root;
  const std::filesystem::path file = root.path / "a.txt";

  writeFile(file, "hello");

  const auto firstTime = std::filesystem::file_time_type::clock::now();

  std::filesystem::last_write_time(file, firstTime);

  oly::assets::FileSource source(root.path);
  const std::optional<uint64_t> before = source.modificationStamp("a.txt");

  writeFile(file, "world");
  std::filesystem::last_write_time(file, firstTime + std::chrono::seconds(5));

  CHECK(before.has_value());
  CHECK(source.modificationStamp("a.txt") != before);
}

TEST_CASE("the file source refuses a path that leaves its root, absolute or through ..") {
  TemporaryRoot root;

  std::filesystem::create_directories(root.path / "inner");
  writeFile(root.path / "outside.txt", "secret");

  oly::assets::FileSource source(root.path / "inner");
  const std::string absolute = (root.path / "outside.txt").string();

  const std::expected<std::vector<std::byte>, std::string> climbed = source.read("../outside.txt", 0, oly::assets::AssetSource::WholeFile);
  const std::expected<std::vector<std::byte>, std::string> absoluteRead = source.read(absolute, 0, oly::assets::AssetSource::WholeFile);

  REQUIRE_FALSE(climbed.has_value());
  CHECK_MESSAGE(climbed.error().contains("read path=../outside.txt"), climbed.error());
  CHECK_MESSAGE(climbed.error().contains("leaves the asset root"), climbed.error());

  REQUIRE_FALSE(absoluteRead.has_value());
  CHECK_MESSAGE(absoluteRead.error().contains("read path=" + absolute), absoluteRead.error());
  CHECK_FALSE(source.modificationStamp("../outside.txt").has_value());
  CHECK_FALSE(source.modificationStamp(absolute).has_value());
}
#endif
