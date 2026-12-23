#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "oly/app/timing.hpp"

namespace oly::app {

  class Engine;

  // The names in it stay valid until the next Engine::setTimingEnabled.
  class FrameRecord {
   private:
    FrameTiming frame_{};
    uint32_t stepCount_ = 0;
    uint32_t maxSteps_ = 0;
    uint32_t stepSystemCount_ = 0;
    uint32_t stepFlushCount_ = 0;
    uint32_t threadCount_ = 0;
    std::vector<StepTiming> steps_;
    std::vector<SystemTiming> stepSystems_;
    std::vector<FlushTiming> stepFlushes_;
    std::vector<BlockTiming> stepBlocks_;
    std::vector<uint32_t> stepBlockCounts_;
    std::vector<SystemTiming> frameSystems_;
    std::vector<FlushTiming> frameFlushes_;

    friend class Engine;

   public:
    const FrameTiming& frame() const noexcept {
      return frame_;
    }
    std::span<const StepTiming> steps() const noexcept;
    std::span<const SystemTiming> stepSystems(uint32_t step) const;
    // slot indexes stepSystems(step), not the SystemId.
    std::span<const BlockTiming> stepBlocks(uint32_t step, uint32_t slot) const;
    std::span<const FlushTiming> stepFlushes(uint32_t step) const;
    std::span<const SystemTiming> frameSystems() const noexcept;
    std::span<const FlushTiming> frameFlushes() const noexcept;

    uint32_t maxSteps() const noexcept {
      return maxSteps_;
    }
    uint32_t stepSystemCount() const noexcept {
      return stepSystemCount_;
    }
    uint32_t stepFlushCount() const noexcept {
      return stepFlushCount_;
    }
  };

}
