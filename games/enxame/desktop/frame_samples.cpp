#include "frame_samples.hpp"

#include "statistics.hpp"

namespace enxame {

  namespace {

    // After a measured frame: the period with the fence wait, the refill of the drained GPU queue, and the join of the
    // fixed steps the pipelined Engine launches to catch up on the wait.
    constexpr uint64_t PerturbedPeriods = 3;

  }

  SampleWindow::SampleWindow(size_t capacity)
    : capacity_(capacity) {
    values_.reserve(capacity);
  }

  void SampleWindow::add(uint64_t value) {
    if (values_.size() < capacity_) {
      values_.push_back(value);
      return;
    }

    values_[oldest_] = value;
    oldest_ = (oldest_ + 1) % capacity_;
  }

  size_t SampleWindow::size() const noexcept {
    return values_.size();
  }

  uint64_t SampleWindow::percentileOrZero(double percent) const {
    if (values_.empty()) {
      return 0;
    }

    std::vector<uint64_t> sorted = values_;

    return percentile(sorted, percent);
  }

  FrameSamples::FrameSamples(size_t capacity, uint32_t measureEvery)
    : periods_(capacity),
      renders_(capacity),
      gpus_(capacity),
      measureEvery_(measureEvery) {}

  void FrameSamples::record(std::chrono::steady_clock::time_point now, uint64_t renderNanoseconds, uint64_t gpuNanoseconds) {
    if (previous_ && !periodPerturbed(frames_)) {
      periods_.add(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(now - *previous_).count()));
    }

    renders_.add(renderNanoseconds);

    // render2d publishes a measurement on the frame after the measured one, and repeats it until the next.
    const bool isNewGpuMeasurement = frames_ > 0 && measured(frames_ - 1) && gpuNanoseconds != 0;

    if (isNewGpuMeasurement) {
      gpus_.add(gpuNanoseconds);
    }

    previous_ = now;
    ++frames_;
  }

  bool FrameSamples::measuresNextFrame() const noexcept {
    return measured(frames_);
  }

  uint64_t FrameSamples::frames() const noexcept {
    return frames_;
  }

  const SampleWindow& FrameSamples::periods() const noexcept {
    return periods_;
  }

  const SampleWindow& FrameSamples::renders() const noexcept {
    return renders_;
  }

  const SampleWindow& FrameSamples::gpus() const noexcept {
    return gpus_;
  }

  bool FrameSamples::measured(uint64_t frame) const noexcept {
    return frame % measureEvery_ == measureEvery_ - 1;
  }

  bool FrameSamples::periodPerturbed(uint64_t frame) const noexcept {
    return frame >= measureEvery_ && frame % measureEvery_ < PerturbedPeriods;
  }

}
