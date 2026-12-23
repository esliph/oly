#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "encoder.hpp"
#include "event_log_file.hpp"
#include "oly/app/host_devices.hpp"
#include "oly/recorder/event_log.hpp"
#include "oly/recorder/plugin.hpp"
#include "stills.hpp"

namespace oly::app {

  class Engine;

}

namespace oly::recorder::detail {

  // The FrameReceiver of the plugin. It counts the images, and the count is the clock of every output.
  class Recording final : public app::FrameReceiver {
   private:
    app::Engine& engine_;
    Config config_;
    app::GpuDevice* device_ = nullptr; // set by the first beginImage
    std::optional<EventLogFile> eventLogFile_;
    Stills stills_;
    std::optional<Encoder> encoder_; // started by the first image, when the size is known
    app::Extent videoSize_{0, 0};
    std::vector<uint8_t> lastImage_; // the pixels of the last image, packed, while an output may need it again
    app::Extent lastSize_{0, 0};
    std::string waitingRows_; // of the EventLog, until an image shows them
    uint64_t imageCount_ = 0;
    bool isWaiting_ = false; // beginImage ran and no image arrived since
    bool isClosed_ = false;

   public:
    Recording(app::Engine& engine, Config config);

    // Once for each frame that is not hidden, before its render phases.
    void beginImage(EventLog& log);

    void receive(const app::FrameImage& image) override;

    // Tries every step and returns the message of each failure. A second call does nothing.
    std::vector<std::string> close(bool repeatSkipped);

   private:
    void connect();
    bool hasSkippedImage() const noexcept;
    void repeatImage();
    void keep(const app::FrameImage& image);
    void writeImage();
    bool hasVideo() const noexcept;
    void writeVideo();
    std::optional<std::string> closeVideo() noexcept;
    std::optional<std::string> closeEventLog();
  };

}
