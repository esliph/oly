#pragma once

#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "oly/app/plugin.hpp"
#include "oly/app/timing.hpp"

namespace oly::app {
  class Engine;
  class FrameRecord;
}

namespace oly::profiler::detail {
  struct RecorderHandle;
}

namespace oly::profiler {
  // The extraction phase, before app::Extract, where the profiler copies the frame that finished.
  struct Record {};

  struct Options {
    uint32_t frames = 600;
  };

  enum class IntervalKind : uint8_t { Frame,
                                      Step,
                                      Extract,
                                      Render,
                                      System,
                                      Blocks,
                                      Flush };

  inline constexpr uint32_t FramesLane = 0;
  inline constexpr uint32_t FrameThreadLane = 1;
  inline constexpr uint32_t SimulationLane = 2;
  inline constexpr uint32_t FirstWorkerLane = 3;

  struct Interval {
    uint64_t startNanoseconds;
    uint64_t endNanoseconds;
    std::string_view name;
    std::string_view phaseName;
    uint32_t lane;
    uint32_t blocks;
    IntervalKind kind;
  };

  struct FrameSample {
    uint64_t number;
    app::FrameTiming timing;
    std::span<const Interval> intervals;
  };

  class Plugin final : public app::Plugin {
   private:
    friend struct detail::RecorderHandle;

    struct Slot {
      uint64_t number;
      app::FrameTiming timing;
      size_t first;
      size_t count;
    };

    app::Engine* engine_ = nullptr;
    Options options_{};
    bool started_ = false;
    bool frozen_ = false;
    bool copiedAny_ = false;
    uint64_t lastCopiedExtractStart_ = 0;
    uint64_t seen_ = 0;
    std::vector<Interval> intervals_;
    std::vector<Slot> slots_;
    uint32_t oldest_ = 0;
    uint32_t kept_ = 0;

   public:
    void install(app::Engine& engine) override;

    // Turns timing on and registers the copy system. Nothing else may turn timing off or on again while it records.
    // A call after a start and before the first frame only replaces the options, so a game can size the ring after a plugin started it.
    void start(const Options& options = {});
    bool started() const noexcept {
      return started_;
    }
    void setFrozen(bool frozen) noexcept {
      frozen_ = frozen;
    }
    bool frozen() const noexcept {
      return frozen_;
    }

    uint32_t frameCount() const noexcept {
      return kept_;
    }
    // Index 0 is the oldest kept frame. The intervals are overwritten by a later frame.
    FrameSample frame(uint32_t index) const;
    uint32_t laneCount() const noexcept;
    std::string laneName(uint32_t lane) const;

    // Chrome trace event JSON of the kept frames, oldest first, which ui.perfetto.dev and chrome://tracing open.
    void writeTrace(std::ostream& out) const;
    // False when the file cannot be opened or written; a failed write may leave a partial file.
    bool writeTrace(const std::filesystem::path& path) const;

   private:
    void recordFinishedFrame();
    void sizeRing(const app::FrameRecord& record);
    size_t reserveIntervals(size_t count);
    void evictOldest();
  };
}
