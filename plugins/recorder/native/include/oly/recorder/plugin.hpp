#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "oly/app/plugin.hpp"
#include "oly/native_host/run.hpp"

namespace oly::recorder {

  namespace detail {

    class Recording;

  }

  // H.264 in a file that a browser plays: yuv420p, with BT.709 converted and tagged, and an odd size padded to an even one.
  std::vector<std::string> defaultEncoderArguments();

  // Read once, when the plugin is installed. An empty path or list turns its output off; with every output off the plugin
  // registers no system and takes no frame from the GpuDevice.
  struct Config {
    std::filesystem::path video{};
    uint32_t framesPerSecond = 60; // image k, from 0, is at k / framesPerSecond seconds, the time of every output
    std::vector<double> stillSeconds{}; // a PNG of the image nearest to each time; empty writes none
    std::filesystem::path stillFolder{}; // of the PNGs; created when it does not exist
    std::filesystem::path eventLog{}; // CSV "time,name,x,y,value" of the EventLog
    std::string encoder = "ffmpeg"; // the program that writes the video, found on the PATH
    std::vector<std::string> encoderArguments = defaultEncoderArguments(); // between the input and the output of the encoder
  };

  // The RunOptions of a recorded run, where each frame is worth one image. seconds 0 runs until the window is closed.
  native_host::RunOptions runOptions(const Config& config, double seconds = 0.0);

  class Plugin final : public app::Plugin {
   private:
    recorder::Config config_;
    app::Engine* engine_ = nullptr;
    std::unique_ptr<detail::Recording> recording_; // null when every output is off

   public:
    using Config = recorder::Config;

    explicit Plugin(Config config = {});
    // Does what finish does when it was not called, and prints a failure to stderr.
    ~Plugin() override;

    void install(app::Engine& engine) override;

    // Stops the recording and closes every output; call it between frames. Throws std::runtime_error with one line for each
    // failure. A second call does nothing.
    void finish();

   private:
    std::vector<std::string> close(bool repeatSkipped);
  };

}
