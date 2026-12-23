#include "stills.hpp"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <stdexcept>
#include <system_error>

#include "oly/core/assert.hpp"
#include "path_text.hpp"

namespace oly::recorder::detail {

  namespace {

    std::string stillName(double seconds) {
      return std::format("still_{:07.2f}.png", seconds);
    }

    void writeToStream(void* stream, void* data, int size) {
      static_cast<std::ofstream*>(stream)->write(static_cast<const char*>(data), size);
    }

  }

  void checkStills(const Config& config) {
    std::vector<std::string> names;

    for (const double seconds : config.stillSeconds) {
      OLY_ASSERT(std::isfinite(seconds) && seconds >= 0.0, "recorder: stillSeconds holds {}, which is not finite and at least 0", seconds);

      names.push_back(stillName(seconds));
    }

    std::ranges::sort(names);

    [[maybe_unused]] const auto repeated = std::ranges::adjacent_find(names);

    OLY_ASSERT(repeated == names.end(), "recorder: two values of stillSeconds have the same file name {}", *repeated);
    OLY_ASSERT(config.stillSeconds.empty() || !config.stillFolder.empty(), "recorder: stillSeconds is set and stillFolder is empty");
  }

  Stills::Stills(const Config& config)
    : folder_(config.stillFolder) {
    for (const double seconds : config.stillSeconds) {
      pending_.push_back({static_cast<uint64_t>(std::llround(seconds * config.framesPerSecond)), seconds});
    }

    std::ranges::sort(pending_, std::ranges::greater{}, &Still::image);
  }

  bool Stills::isPending() const noexcept {
    return !pending_.empty();
  }

  void Stills::createFolder() const {
    if (pending_.empty()) {
      return;
    }

    std::error_code error;

    std::filesystem::create_directories(folder_, error);

    if (error) {
      throw std::runtime_error("recorder: cannot create the folder " + pathText(folder_) + ": " + error.message());
    }
  }

  void Stills::write(uint64_t number, std::span<const uint8_t> rgba, app::Extent size) {
    while (!pending_.empty() && pending_.back().image == number) {
      const std::filesystem::path path = folder_ / stillName(pending_.back().seconds);

      // Taken before the write: a picture that fails is reported by its own error, not as never reached.
      pending_.pop_back();

      rgb_.clear();

      for (size_t offset = 0; offset < rgba.size(); offset += 4) {
        rgb_.insert(rgb_.end(), {rgba[offset], rgba[offset + 1], rgba[offset + 2]});
      }

      // A stream opens any path on Windows, where stb_image_write takes only the code page.
      std::ofstream file(path, std::ios::binary);
      const int width = static_cast<int>(size.width);
      const bool isEncoded = stbi_write_png_to_func(&writeToStream, &file, width, static_cast<int>(size.height), 3, rgb_.data(), width * 3) != 0;

      file.close();

      if (!isEncoded || !file) {
        throw std::runtime_error("recorder: cannot write the still " + pathText(path));
      }
    }
  }

  std::vector<std::string> Stills::missing() const {
    std::vector<std::string> messages;

    for (auto still = pending_.rbegin(); still != pending_.rend(); ++still) {
      messages.push_back(std::format("recorder: the still at {:.2f} s was never reached", still->seconds));
    }

    return messages;
  }

}
