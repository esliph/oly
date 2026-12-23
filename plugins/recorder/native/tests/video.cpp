#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_platform_defines.h>
#include <doctest/doctest.h>

#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/recorder/plugin.hpp"
#include "session.hpp"

using oly::app::Render;
using oly::recorder::Config;
using recorder_testing::readFile;
using recorder_testing::scratchFolder;
using recorder_testing::Session;

namespace {

  constexpr uint32_t Width = 32;
  constexpr uint32_t Height = 18;
  constexpr size_t ImageBytes = static_cast<size_t>(Width) * Height * 4;

  // Built beside this test.
  std::string testEncoder() {
    return std::string(SDL_GetBasePath()) + "recorder_test_encoder";
  }

  Config videoTo(const std::filesystem::path& path, std::vector<std::string> encoderArguments = {}) {
    return {.video = path, .framesPerSecond = 10, .encoder = testEncoder(), .encoderArguments = std::move(encoderArguments)};
  }

  // The image of the FakeDevice that each image of the video holds, after checking its other bytes.
  std::vector<int> imagesOf(const std::filesystem::path& path, uint32_t width = Width, uint32_t height = Height) {
    const std::string bytes = readFile(path);
    const size_t imageBytes = static_cast<size_t>(width) * height * 4;
    std::vector<int> images;

    REQUIRE(bytes.size() % imageBytes == 0);

    for (size_t start = 0; start < bytes.size(); start += imageBytes) {
      const int image = static_cast<uint8_t>(bytes[start + 2]);
      bool isWhole = true;

      for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
          const size_t offset = start + (static_cast<size_t>(y) * width + x) * 4;

          isWhole = isWhole && static_cast<uint8_t>(bytes[offset]) == static_cast<uint8_t>(x) && static_cast<uint8_t>(bytes[offset + 1]) == static_cast<uint8_t>(y) && static_cast<uint8_t>(bytes[offset + 2]) == image && bytes[offset + 3] == 0;
        }
      }

      CHECK(isWhole);
      images.push_back(image);
    }

    return images;
  }

  std::filesystem::path argumentsFileOf(const std::filesystem::path& video) {
    std::filesystem::path path = video;

    path += ".arguments";

    return path;
  }

  void failRender() {
    throw std::runtime_error("render failed");
  }

  struct Failing {
    bool fails = false;
  };

  void failRenderOnRequest(oly::app::FrameRes<const Failing> failing) {
    if (failing->fails) {
      failRender();
    }
  }

}

TEST_CASE("each frame gives the encoder one image, packed, also when the rows are padded") {
  const std::filesystem::path video = scratchFolder("images") / "video.raw";
  Session session(videoTo(video));

  session.device().padding = 7;
  session.frame(5);
  session.recorder().finish();

  CHECK(imagesOf(video) == std::vector<int>{0, 1, 2, 3, 4});
}

TEST_CASE("images larger than the buffer of a pipe reach the encoder whole") {
  const std::filesystem::path video = scratchFolder("large") / "video.raw";
  Session session(videoTo(video));

  session.device().size = {640, 360};
  session.frame(3);
  session.recorder().finish();

  CHECK(imagesOf(video, 640, 360) == std::vector<int>{0, 1, 2});
}

TEST_CASE("the encoder gets the input of the recording, then encoderArguments, then the file") {
  const std::filesystem::path video = scratchFolder("arguments") / "video.raw";
  Config config = videoTo(video);

  config.encoderArguments = oly::recorder::defaultEncoderArguments();

  Session session(config);

  session.frame();
  session.recorder().finish();

  std::string expected = "-hide_banner\n-loglevel\nerror\n-y\n-f\nrawvideo\n-pixel_format\nrgba\n-video_size\n32x18\n-framerate\n10\n-i\npipe:0\n";

  for (const std::string& argument : oly::recorder::defaultEncoderArguments()) {
    expected += argument + '\n';
  }

  const std::u8string path = video.u8string();

  expected += "file:" + std::string(path.begin(), path.end()) + '\n';

  CHECK(readFile(argumentsFileOf(video)) == expected);
}

TEST_CASE("a path with a space, a quote, a leading dash, a colon or an accent is one file") {
  const std::filesystem::path previous = std::filesystem::current_path();

  // A leading dash shows only in a relative path.
  std::filesystem::current_path(scratchFolder("paths"));

  std::vector<std::filesystem::path> names{u8"a b.raw", u8"it's.raw", u8"-lead.raw", u8"ã.raw"};

#ifndef SDL_PLATFORM_WINDOWS
  names.emplace_back(u8"x:y.raw");
#endif

  for (const std::filesystem::path& name : names) {
    Session session(videoTo(name));

    session.frame();
    session.recorder().finish();

    CHECK(imagesOf(name) == std::vector<int>{0});
  }

  std::filesystem::current_path(previous);
}

TEST_CASE("a skipped image repeats the one before it, also the last one") {
  const std::filesystem::path video = scratchFolder("skips") / "video.raw";
  Session session(videoTo(video));

  session.frame(2);
  session.device().skip = true;
  session.frame();
  session.device().skip = false;
  session.frame();
  session.device().skip = true;
  session.frame();
  session.recorder().finish();

  CHECK(imagesOf(video) == std::vector<int>{0, 1, 1, 2, 2});
}

TEST_CASE("an encoder that does not exist stops the frame with its name") {
  Config config = videoTo(scratchFolder("no_encoder") / "video.raw");

  config.encoder = "oly-no-such-encoder";

  Session session(config);

  CHECK_THROWS_WITH_AS(session.frame(), doctest::Contains("oly-no-such-encoder"), std::runtime_error);
}

TEST_CASE("an encoder that stops reading stops the frame, also when it ends with 0") {
  Session session(videoTo(scratchFolder("stops_reading") / "video.raw", {"--exit-after", "1000"}));

  session.device().size = {640, 360};

  std::string message;

  try {
    session.frame(10);
  } catch (const std::runtime_error& error) {
    message = error.what();
  }

  CHECK(message.find("recorder_test_encoder stopped reading at image ") != std::string::npos);
}

TEST_CASE("an encoder that ends with an error makes finish throw its code") {
  Session session(videoTo(scratchFolder("exit_code") / "video.raw", {"--exit-code", "3"}));

  session.frame(2);

  CHECK_THROWS_WITH_AS(session.recorder().finish(), doctest::Contains("ended with code 3"), std::runtime_error);
}

TEST_CASE("without finish the destructor closes the video and does not throw on a failure") {
  const std::filesystem::path video = scratchFolder("destructor") / "video.raw";

  {
    Session session(videoTo(video, {"--exit-code", "3"}));

    session.frame(2);
  }

  CHECK(imagesOf(video) == std::vector<int>{0, 1});
}

TEST_CASE("a new size of the window stops the frame with both sizes") {
  Session session(videoTo(scratchFolder("resize") / "video.raw"));

  session.frame(2);
  session.device().size = {40, 20};

  CHECK_THROWS_WITH_AS(session.frame(), doctest::Contains("from 32x18 to 40x20"), std::runtime_error);
}

TEST_CASE("after a frame that threw the video holds only the images already drawn") {
  const std::filesystem::path video = scratchFolder("render_threw") / "video.raw";

  {
    Session session(videoTo(video));
    Failing& failing = session.engine.insertFrameResource(Failing{});

    session.engine.addSystem<&failRenderOnRequest>(Render{}, "failRender");
    session.frame(2);
    failing.fails = true;

    CHECK_THROWS_WITH_AS(session.frame(), "render failed", std::runtime_error);
  }

  CHECK(imagesOf(video) == std::vector<int>{0, 1});
}

TEST_CASE("a video with no image makes finish throw its path, and starts no encoder") {
  const std::filesystem::path video = scratchFolder("no_image") / "video.raw";
  Session session(videoTo(video));

  session.engine.setHidden(true);
  session.frame(3);

  CHECK_THROWS_WITH_AS(session.recorder().finish(), doctest::Contains(video.string().c_str()), std::runtime_error);
  CHECK_FALSE(std::filesystem::exists(argumentsFileOf(video)));
}
