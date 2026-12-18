#include "oly/app/frame_record.hpp"

#include "oly/core/assert.hpp"

namespace oly::app {
  std::span<const StepTiming> FrameRecord::steps() const noexcept {
    return std::span<const StepTiming>(steps_).first(stepCount_);
  }

  std::span<const SystemTiming> FrameRecord::stepSystems(uint32_t step) const {
    OLY_ASSERT(step < stepCount_, "stepSystems: step %u of %u", step, stepCount_);

    return std::span<const SystemTiming>(stepSystems_).subspan(static_cast<size_t>(step) * stepSystemCount_, stepSystemCount_);
  }

  std::span<const BlockTiming> FrameRecord::stepBlocks(uint32_t step, uint32_t slot) const {
    OLY_ASSERT(step < stepCount_, "stepBlocks: step %u of %u", step, stepCount_);
    OLY_ASSERT(slot < stepSystemCount_, "stepBlocks: slot %u of %u", slot, stepSystemCount_);

    const size_t entry = static_cast<size_t>(step) * stepSystemCount_ + slot;

    return std::span<const BlockTiming>(stepBlocks_).subspan(entry * threadCount_, stepBlockCounts_[entry]);
  }

  std::span<const FlushTiming> FrameRecord::stepFlushes(uint32_t step) const {
    OLY_ASSERT(step < stepCount_, "stepFlushes: step %u of %u", step, stepCount_);

    return std::span<const FlushTiming>(stepFlushes_).subspan(static_cast<size_t>(step) * stepFlushCount_, stepFlushCount_);
  }

  std::span<const SystemTiming> FrameRecord::frameSystems() const noexcept {
    return frameSystems_;
  }

  std::span<const FlushTiming> FrameRecord::frameFlushes() const noexcept {
    return frameFlushes_;
  }
}
