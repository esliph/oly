#include "oly/recorder/plugin.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <utility>

#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/core/assert.hpp"
#include "oly/recorder/event_log.hpp"
#include "recording.hpp"
#include "stills.hpp"

namespace oly::recorder {

  namespace detail {

    struct RecordingHandle {
      Recording* recording;
    };

  }

  namespace {

    // Absorbs the rounding of fixedDeltaTime, as the Engine does when it counts the steps of a frame.
    constexpr double StepTolerance = 1e-9;

    void beginImage(app::FrameRes<const detail::RecordingHandle> handle, app::Res<EventLog> log) {
      handle->recording->beginImage(*log);
    }

    EventLog& eventLogOf(ecs::World& world) {
      if (EventLog* found = world.tryResource<EventLog>()) {
        return *found;
      }

      return world.insertResource(EventLog{});
    }

  }

  std::vector<std::string> defaultEncoderArguments() {
    return {"-vf",
            "pad=ceil(iw/2)*2:ceil(ih/2)*2,scale=out_color_matrix=bt709:out_range=tv,format=yuv420p,"
            "setparams=color_primaries=bt709:color_trc=bt709:colorspace=bt709:range=tv",
            "-c:v", "libx264", "-preset", "veryfast", "-crf", "18", "-movflags", "+faststart"};
  }

  native_host::RunOptions runOptions(const Config& config, double seconds) {
    OLY_ASSERT(config.framesPerSecond > 0, "recorder: framesPerSecond must be above 0");
    OLY_ASSERT(std::isfinite(seconds) && seconds >= 0.0, "runOptions: seconds={} is not finite and at least 0", seconds);

    native_host::RunOptions options{.frameSeconds = 1.0 / config.framesPerSecond};

    if (seconds > 0.0) {
      const long long frames = std::llround(seconds * config.framesPerSecond);

      options.maxFrames = static_cast<uint64_t>(std::max(frames, 1LL));
    }

    return options;
  }

  Plugin::Plugin(Config config)
    : config_(std::move(config)) {}

  Plugin::~Plugin() {
    for (const std::string& failure : close(false)) {
      std::fprintf(stderr, "%s\n", failure.c_str());
    }
  }

  void Plugin::install(app::Engine& engine) {
    OLY_ASSERT(config_.framesPerSecond > 0, "recorder: framesPerSecond must be above 0");

    // A frame runs at most maxStepsPerFrame steps and discards the rest of its time, which would slow the game down.
    [[maybe_unused]] const double stepsPerImage = 1.0 / (config_.framesPerSecond * engine.fixedDeltaTime());

    OLY_ASSERT(stepsPerImage <= engine.maxStepsPerFrame() + StepTolerance, "recorder: framesPerSecond={} needs {} fixed steps per image, and maxStepsPerFrame is {}", config_.framesPerSecond,
               std::ceil(stepsPerImage), engine.maxStepsPerFrame());

    detail::checkStills(config_);

    engine_ = &engine;

    const bool logsEvents = !config_.eventLog.empty();
    const bool recordsAnything = logsEvents || !config_.video.empty() || !config_.stillSeconds.empty();

    eventLogOf(engine.world()).reset(logsEvents);

    if (!recordsAnything) {
      return;
    }

    recording_ = std::make_unique<detail::Recording>(engine, config_);
    engine.insertFrameResource(detail::RecordingHandle{recording_.get()});
    engine.addSystem<&beginImage>(app::ExtractBefore{}, "recorder.beginImage");
  }

  void Plugin::finish() {
    const std::vector<std::string> failures = close(true);

    if (failures.empty()) {
      return;
    }

    std::string message = failures.front();

    for (size_t index = 1; index < failures.size(); ++index) {
      message += '\n' + failures[index];
    }

    throw std::runtime_error(message);
  }

  std::vector<std::string> Plugin::close(bool repeatSkipped) {
    if (recording_ == nullptr) {
      return {};
    }

    // world() waits for the steps of a pipelined Engine, which may be adding to the log.
    if (EventLog* log = engine_->world().tryResource<EventLog>()) {
      log->reset(false);
    }

    return recording_->close(repeatSkipped);
  }

}
