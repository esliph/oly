#include "recording.hpp"

#include <cstring>
#include <exception>
#include <stdexcept>
#include <utility>

#include "oly/app/engine.hpp"

namespace oly::recorder::detail {

  Recording::Recording(app::Engine& engine, Config config)
    : engine_(engine),
      config_(std::move(config)),
      stills_(config_) {}

  void Recording::beginImage(EventLog& log) {
    if (isClosed_) {
      return;
    }

    if (device_ == nullptr) {
      connect();
    }

    if (hasSkippedImage()) {
      repeatImage();
    }

    log.moveRowsTo(waitingRows_);
    isWaiting_ = true;
  }

  void Recording::receive(const app::FrameImage& image) {
    // Before the writes, so a failure of one never makes the next frame repeat this image.
    isWaiting_ = false;

    if (eventLogFile_) {
      eventLogFile_->write(static_cast<double>(imageCount_) / config_.framesPerSecond, waitingRows_);
    }

    waitingRows_.clear();

    if (stills_.isPending()) {
      keep(image);
    }

    writeImage();
  }

  std::vector<std::string> Recording::close(bool repeatSkipped) {
    std::vector<std::string> failures;

    if (isClosed_) {
      return failures;
    }

    isClosed_ = true;

    if (device_ != nullptr) {
      device_->setFrameReceiver(nullptr);
    }

    if (repeatSkipped && hasSkippedImage()) {
      try {
        repeatImage();
      } catch (const std::exception& error) {
        failures.emplace_back(error.what());
      }
    }

    if (eventLogFile_) {
      if (std::optional<std::string> failure = eventLogFile_->close()) {
        failures.push_back(std::move(*failure));
      }
    }

    for (std::string& failure : stills_.missing()) {
      failures.push_back(std::move(failure));
    }

    return failures;
  }

  void Recording::connect() {
    const app::FrameService<app::GpuDevice>* service = engine_.tryFrameResource<app::FrameService<app::GpuDevice>>();

    if (service == nullptr) {
      throw std::runtime_error("recorder: no GpuDevice: a recording needs a renderer plugin and a window");
    }

    stills_.createFolder();

    if (!config_.eventLog.empty()) {
      eventLogFile_.emplace(config_.eventLog);
    }

    service->implementation->setFrameReceiver(this);
    device_ = service->implementation;
  }

  // The frame before asked for an image and the GpuDevice skipped it. Before the first image there is none to repeat.
  bool Recording::hasSkippedImage() const noexcept {
    return isWaiting_ && imageCount_ > 0;
  }

  // The time passes, but the rows wait for an image that shows their events.
  void Recording::repeatImage() {
    writeImage();
  }

  void Recording::keep(const app::FrameImage& image) {
    const size_t rowBytes = static_cast<size_t>(image.size.width) * 4;

    lastImage_.resize(rowBytes * image.size.height);
    lastSize_ = image.size;

    for (size_t row = 0; row < image.size.height; ++row) {
      std::memcpy(lastImage_.data() + row * rowBytes, image.pixels.data() + row * image.rowBytes, rowBytes);
    }
  }

  // Writes the kept image as the next one.
  void Recording::writeImage() {
    stills_.write(imageCount_, lastImage_, lastSize_);
    ++imageCount_;
  }

}
