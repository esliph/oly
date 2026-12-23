#include "recording.hpp"

#include <cstring>
#include <exception>
#include <format>
#include <stdexcept>
#include <utility>

#include "oly/app/engine.hpp"
#include "path_text.hpp"

namespace oly::recorder::detail {

  namespace {

    std::vector<std::string> encoderCommand(const Config& config, app::Extent size) {
      std::vector<std::string> command{config.encoder, "-hide_banner", "-loglevel", "error", "-y", "-f", "rawvideo", "-pixel_format", "rgba"};

      command.insert(command.end(), {"-video_size", std::format("{}x{}", size.width, size.height), "-framerate", std::to_string(config.framesPerSecond), "-i", "pipe:0"});
      command.insert(command.end(), config.encoderArguments.begin(), config.encoderArguments.end());
      // The prefix keeps a path that starts with a dash or holds a colon from being read as an option or a protocol.
      command.push_back("file:" + pathText(config.video));

      return command;
    }

  }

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

    if (hasVideo() || stills_.isPending()) {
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

    if (std::optional<std::string> failure = closeVideo()) {
      failures.push_back(std::move(*failure));
    }

    if (std::optional<std::string> failure = closeEventLog()) {
      failures.push_back(std::move(*failure));
    }

    for (std::string& failure : stills_.missing()) {
      failures.push_back(std::move(failure));
    }

    return failures;
  }

  std::optional<std::string> Recording::closeEventLog() {
    if (config_.eventLog.empty()) {
      return std::nullopt;
    }

    if (!eventLogFile_) {
      return "recorder: no image for the event log " + pathText(config_.eventLog);
    }

    return eventLogFile_->close();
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
    if (hasVideo()) {
      writeVideo();
    }

    stills_.write(imageCount_, lastImage_, lastSize_);
    ++imageCount_;
  }

  bool Recording::hasVideo() const noexcept {
    return !config_.video.empty();
  }

  void Recording::writeVideo() {
    if (!encoder_) {
      encoder_.emplace(encoderCommand(config_, lastSize_));
      videoSize_ = lastSize_;
    }

    const bool isResized = lastSize_.width != videoSize_.width || lastSize_.height != videoSize_.height;

    if (isResized) {
      throw std::runtime_error(std::format("recorder: the window changed from {}x{} to {}x{} during the video", videoSize_.width, videoSize_.height, lastSize_.width, lastSize_.height));
    }

    if (!encoder_->write(lastImage_)) {
      throw std::runtime_error(std::format("recorder: the encoder {} stopped reading at image {}", config_.encoder, imageCount_));
    }
  }

  std::optional<std::string> Recording::closeVideo() noexcept {
    if (!hasVideo()) {
      return std::nullopt;
    }

    if (!encoder_) {
      return "recorder: no image for the video " + pathText(config_.video);
    }

    const std::optional<int> exitCode = encoder_->close();

    encoder_.reset();

    if (!exitCode) {
      return "recorder: cannot wait for the encoder " + config_.encoder;
    }

    if (*exitCode < 0) {
      return std::format("recorder: the encoder {} ended by signal {}", config_.encoder, -*exitCode);
    }

    if (*exitCode != 0) {
      return std::format("recorder: the encoder {} ended with code {}", config_.encoder, *exitCode);
    }

    return std::nullopt;
  }

}
