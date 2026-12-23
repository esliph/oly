#include <doctest/doctest.h>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#include <stb_image.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/recorder/plugin.hpp"
#include "session.hpp"

using recorder_testing::readFile;
using recorder_testing::scratchFolder;
using recorder_testing::Session;

namespace {

  struct Picture {
    int width = 0;
    int height = 0;
    int channels = 0;
    std::vector<uint8_t> pixels;

    // Pixel (x, y) of image n of the FakeDevice is {x, y, n}: blue tells which image the picture holds.
    uint8_t image() const {
      return pixels.at(2);
    }
  };

  Picture readPicture(const std::filesystem::path& path) {
    const std::string bytes = readFile(path);
    Picture picture;
    stbi_uc* decoded = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()), static_cast<int>(bytes.size()), &picture.width, &picture.height, &picture.channels, 0);

    REQUIRE(decoded != nullptr);

    picture.pixels.assign(decoded, decoded + static_cast<size_t>(picture.width) * picture.height * picture.channels);
    stbi_image_free(decoded);

    return picture;
  }

}

TEST_CASE("a still holds the image nearest to its time and is named by the time asked") {
  const std::filesystem::path folder = scratchFolder("nearest");
  Session session({.framesPerSecond = 10, .stillSeconds = {1.24, 1.26}, .stillFolder = folder});

  session.frame(14);
  session.recorder().finish();

  CHECK(readPicture(folder / "still_0001.24.png").image() == 12);
  CHECK(readPicture(folder / "still_0001.26.png").image() == 13);
}

TEST_CASE("stills out of order work, and two on one image give two files") {
  const std::filesystem::path folder = scratchFolder("out_of_order");
  Session session({.framesPerSecond = 10, .stillSeconds = {0.52, 0.2, 0.48}, .stillFolder = folder});

  session.frame(6);
  session.recorder().finish();

  CHECK(readPicture(folder / "still_0000.20.png").image() == 2);
  CHECK(readPicture(folder / "still_0000.48.png").image() == 5);
  CHECK(readPicture(folder / "still_0000.52.png").image() == 5);
}

TEST_CASE("a still is an opaque picture of the whole image, also when its rows are padded") {
  const std::filesystem::path folder = scratchFolder("pixels");
  Session session({.framesPerSecond = 10, .stillSeconds = {0.1}, .stillFolder = folder});

  session.device().padding = 7;
  session.frame(2);
  session.recorder().finish();

  const Picture picture = readPicture(folder / "still_0000.10.png");

  REQUIRE(picture.width == 32);
  REQUIRE(picture.height == 18);
  REQUIRE(picture.channels == 3);

  for (int y = 0; y < picture.height; ++y) {
    for (int x = 0; x < picture.width; ++x) {
      const size_t offset = (static_cast<size_t>(y) * picture.width + x) * 3;

      CHECK(picture.pixels[offset] == x);
      CHECK(picture.pixels[offset + 1] == y);
      CHECK(picture.pixels[offset + 2] == 1);
    }
  }
}

TEST_CASE("the folder of the stills is created") {
  const std::filesystem::path folder = scratchFolder("created") / "stills" / std::filesystem::path(u8"ã");
  Session session({.framesPerSecond = 10, .stillSeconds = {0.0}, .stillFolder = folder});

  session.frame();
  session.recorder().finish();

  CHECK(std::filesystem::exists(folder / "still_0000.00.png"));
}

TEST_CASE("a still of a skipped image holds the image before it") {
  const std::filesystem::path folder = scratchFolder("skipped");
  Session session({.framesPerSecond = 10, .stillSeconds = {0.2}, .stillFolder = folder});

  session.frame(2);
  session.device().skip = true;
  session.frame();
  session.device().skip = false;
  session.frame();
  session.recorder().finish();

  CHECK(readPicture(folder / "still_0000.20.png").image() == 1);
}

TEST_CASE("a still at the end of the run is never reached, and finish says which") {
  const std::filesystem::path folder = scratchFolder("never_reached");
  Session session({.framesPerSecond = 10, .stillSeconds = {1.0}, .stillFolder = folder});

  session.frame(10);

  CHECK_THROWS_WITH_AS(session.recorder().finish(), doctest::Contains("1.00"), std::runtime_error);
}

TEST_CASE("a folder of stills that is a file stops the frame with its path") {
  const std::filesystem::path folder = scratchFolder("is_a_file") / "stills";

  std::ofstream(folder) << "not a folder";

  Session session({.framesPerSecond = 10, .stillSeconds = {0.0}, .stillFolder = folder});

  CHECK_THROWS_WITH_AS(session.frame(), doctest::Contains(folder.string().c_str()), std::runtime_error);
}
