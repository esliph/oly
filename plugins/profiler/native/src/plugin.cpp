#include "oly/profiler/plugin.hpp"

#include <algorithm>

#include "oly/app/engine.hpp"
#include "oly/core/assert.hpp"

namespace oly::profiler {

  namespace detail {

    struct RecorderHandle {
      Plugin* plugin;

      void record() const {
        plugin->recordFinishedFrame();
      }
    };

  }

  namespace {

    void record(app::FrameRes<const detail::RecorderHandle> handle) {
      handle->record();
    }

    uint32_t laneOf(uint32_t thread, uint32_t callingLane) {
      return thread == 0 ? callingLane : FirstWorkerLane + thread - 1;
    }

    app::FrameTiming boundsOf(const app::FrameTiming& timing) {
      app::FrameTiming bounds = timing;

      if (timing.steps == 0) {
        bounds.stepsStartNanoseconds = timing.extractStartNanoseconds;
        bounds.stepsEndNanoseconds = timing.extractEndNanoseconds;
      }

      return bounds;
    }

    Interval* writeSystem(Interval* out, const app::SystemTiming& system, uint32_t callingLane) {
      if (system.ran) {
        *out++ = Interval{system.startNanoseconds, system.endNanoseconds, system.name, system.phaseName, laneOf(system.thread, callingLane), system.blocks, IntervalKind::System};
      }

      return out;
    }

    Interval* writeFlush(Interval* out, const app::FlushTiming& flush, uint32_t callingLane) {
      *out = Interval{flush.startNanoseconds, flush.endNanoseconds, flush.phaseName, flush.phaseName, callingLane, 0, IntervalKind::Flush};
      return out + 1;
    }

    Interval* writeStep(Interval* out, const app::FrameRecord& record, uint32_t step, uint32_t callingLane, uint32_t markLane) {
      const app::StepTiming& bounds = record.steps()[step];

      *out++ = Interval{bounds.startNanoseconds, bounds.endNanoseconds, "step", {}, markLane, 0, IntervalKind::Step};

      const std::span<const app::SystemTiming> systems = record.stepSystems(step);

      for (uint32_t slot = 0; slot < systems.size(); ++slot) {
        out = writeSystem(out, systems[slot], callingLane);

        for (const app::BlockTiming& block : record.stepBlocks(step, slot)) {
          *out++ = Interval{block.startNanoseconds, block.endNanoseconds, systems[slot].name, systems[slot].phaseName, laneOf(block.thread, callingLane), block.blocks, IntervalKind::Blocks};
        }
      }

      for (const app::FlushTiming& flush : record.stepFlushes(step)) {
        out = writeFlush(out, flush, callingLane);
      }

      return out;
    }

    size_t intervalCount(const app::FrameRecord& record) {
      size_t count = 3 + record.frameFlushes().size();

      for (const app::SystemTiming& system : record.frameSystems()) {
        count += system.ran ? 1 : 0;
      }

      for (uint32_t step = 0; step < record.steps().size(); ++step) {
        count += 1 + record.stepFlushes(step).size();

        const std::span<const app::SystemTiming> systems = record.stepSystems(step);

        for (uint32_t slot = 0; slot < systems.size(); ++slot) {
          count += (systems[slot].ran ? 1 : 0) + record.stepBlocks(step, slot).size();
        }
      }

      return count;
    }

  }

  Plugin::Plugin(Config config)
    : config_(config) {}

  void Plugin::install(app::Engine& engine) {
    engine_ = &engine;
  }

  void Plugin::start() {
    OLY_ASSERT(!engine_->registrationClosed(), "profiler::Plugin::start: called after the first frame");
    OLY_ASSERT(config_.frames >= 1, "profiler::Plugin::start: Config::frames must be at least 1");

    if (started_) {
      return;
    }

    started_ = true;

    engine_->setTimingEnabled(true);
    engine_->insertFrameResource(detail::RecorderHandle{this});
    engine_->addPhase<Record>(app::Extraction{}).before<app::ExtractBefore>();
    engine_->addSystem<&record>(Record{}, "profiler.record");
  }

  FrameSample Plugin::frame(uint32_t index) const {
    OLY_ASSERT(index < kept_, "profiler::Plugin::frame: frame {} of {}", index, kept_);

    const Slot& slot = slots_[(oldest_ + index) % slots_.size()];

    return FrameSample{slot.number, slot.timing, std::span<const Interval>(intervals_).subspan(slot.first, slot.count)};
  }

  uint32_t Plugin::laneCount() const noexcept {
    return FirstWorkerLane + engine_->threadCount() - 1;
  }

  std::string Plugin::laneName(uint32_t lane) const {
    switch (lane) {
      case FramesLane:
        return "frames";
      case FrameThreadLane:
        return "frame";
      case SimulationLane:
        return "simulation";
      default:
        return "worker " + std::to_string(lane - FirstWorkerLane + 1);
    }
  }

  void Plugin::sizeRing(const app::FrameRecord& record) {
    const size_t systems = record.stepSystemCount();
    const size_t step = 1 + systems + systems * engine_->threadCount() + record.stepFlushCount();
    const size_t outsideSteps = 3 + record.frameSystems().size() + record.frameFlushes().size();

    intervals_.resize(config_.frames * (step + outsideSteps) + (record.maxSteps() - 1) * step);
    slots_.resize(config_.frames);
  }

  void Plugin::evictOldest() {
    oldest_ = static_cast<uint32_t>((oldest_ + 1) % slots_.size());
    --kept_;
  }

  // Frames lie in the ring in age order, so the ones a new frame overwrites are the oldest; a frame that wraps first drops
  // the ones left between the newest and the end, which are older than those at the start.
  size_t Plugin::reserveIntervals(size_t count) {
    OLY_ASSERT(count <= intervals_.size(), "profiler: a frame of {} intervals in a ring of {}", count, intervals_.size());

    if (kept_ == slots_.size()) {
      evictOldest();
    }

    if (kept_ == 0) {
      return 0;
    }

    const Slot& newest = slots_[(oldest_ + kept_ - 1) % slots_.size()];
    size_t first = newest.first + newest.count;

    if (first + count > intervals_.size()) {
      while (kept_ > 0 && slots_[oldest_].first >= first) {
        evictOldest();
      }

      first = 0;
    }

    while (kept_ > 0 && slots_[oldest_].first < first + count && slots_[oldest_].first + slots_[oldest_].count > first) {
      evictOldest();
    }

    return first;
  }

  void Plugin::recordFinishedFrame() {
    // A restart empties the record too, and the names the ring holds dangle after either.
    OLY_ASSERT(engine_->timingEnabled(), "profiler: timing turned off while the profiler records");

    const app::FrameRecord& record = engine_->lastFrameRecord();

    if (record.maxSteps() == 0) {
      OLY_ASSERT(!copiedAny_, "profiler: timing turned off while the profiler records");

      return;
    }

    // A frame that threw never finished: the record is still the one copied before.
    if (copiedAny_ && record.frame().extractStartNanoseconds == lastCopiedExtractStart_) {
      return;
    }

    copiedAny_ = true;
    lastCopiedExtractStart_ = record.frame().extractStartNanoseconds;
    ++seen_;

    if (frozen_) {
      return;
    }

    if (slots_.empty()) {
      sizeRing(record);
    }

    const size_t count = intervalCount(record);
    const size_t first = reserveIntervals(count);

    const app::FrameTiming& timing = record.frame();
    const app::FrameTiming bounds = boundsOf(timing);

    const bool pipelined = engine_->pipelined();

    // The steps a pipelined frame joined ran beside the frame before: its bar is the frame thread's span, or every bar of a steady
    // frame rate would include the previous render.
    const uint64_t start = pipelined ? timing.extractStartNanoseconds : std::min(bounds.stepsStartNanoseconds, timing.extractStartNanoseconds);
    const uint64_t end = pipelined ? std::max(timing.extractEndNanoseconds, timing.renderEndNanoseconds) : std::max({bounds.stepsEndNanoseconds, timing.extractEndNanoseconds, timing.renderEndNanoseconds});

    const uint32_t stepLane = pipelined ? SimulationLane : FrameThreadLane;
    const uint32_t stepMarkLane = pipelined ? SimulationLane : FramesLane;

    Interval* out = intervals_.data() + first;
    *out++ = Interval{start, end, "frame", {}, FramesLane, 0, IntervalKind::Frame};
    *out++ = Interval{timing.extractStartNanoseconds, timing.extractEndNanoseconds, "extract", {}, FramesLane, 0, IntervalKind::Extract};
    *out++ = Interval{timing.renderStartNanoseconds, timing.renderEndNanoseconds, "render", {}, FramesLane, 0, IntervalKind::Render};

    for (uint32_t step = 0; step < record.steps().size(); ++step) {
      out = writeStep(out, record, step, stepLane, stepMarkLane);
    }

    for (const app::SystemTiming& system : record.frameSystems()) {
      out = writeSystem(out, system, FrameThreadLane);
    }

    for (const app::FlushTiming& flush : record.frameFlushes()) {
      out = writeFlush(out, flush, FrameThreadLane);
    }

    slots_[(oldest_ + kept_) % slots_.size()] = Slot{seen_, timing, first, count};
    ++kept_;
  }

}
