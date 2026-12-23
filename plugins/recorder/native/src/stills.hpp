#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "oly/app/host_devices.hpp"
#include "oly/recorder/plugin.hpp"

namespace oly::recorder::detail {

  // A contract of the stills of a Config that the plugin checks at install.
  void checkStills(const Config& config);

  // The pictures that stillSeconds asks, each taken from the image nearest to its time.
  class Stills {
   private:
    struct Still {
      uint64_t image;
      double seconds;
    };

    std::filesystem::path folder_;
    std::vector<Still> pending_; // the latest image first, so the next one to write is at the back
    std::vector<uint8_t> rgb_;

   public:
    explicit Stills(const Config& config);

    bool isPending() const noexcept;

    // Does nothing without a still. Throws std::runtime_error with the path.
    void createFolder() const;

    // Writes the pictures of image `number` from its pixels, packed RGBA rows. Throws std::runtime_error with the path.
    void write(uint64_t number, std::span<const uint8_t> rgba, app::Extent size);

    // One message for each still whose image never came.
    std::vector<std::string> missing() const;
  };

}
