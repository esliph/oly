#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace enxame {
  // The most recent `capacity` values, in memory allocated once.
  class SampleWindow {
   private:
    std::vector<uint64_t> values_;
    size_t capacity_;
    size_t oldest_ = 0;

   public:
    explicit SampleWindow(size_t capacity);

    void add(uint64_t value);
    size_t size() const noexcept;
    // 0 when no value was added.
    uint64_t percentileOrZero(double percent) const;
  };

  // The samples of a frame report. One frame in `measureEvery` takes the GPU fence, and the periods the wait on it
  // perturbs stay out of periods().
  class FrameSamples {
   private:
    SampleWindow periods_;
    SampleWindow renders_;
    SampleWindow gpus_;
    std::optional<std::chrono::steady_clock::time_point> previous_;
    uint64_t frames_ = 0;
    uint32_t measureEvery_;

   public:
    FrameSamples(size_t capacity, uint32_t measureEvery);

    // Called once per presented frame, after its render and before its present, with that frame's render2d statistics.
    void record(std::chrono::steady_clock::time_point now, uint64_t renderNanoseconds, uint64_t gpuNanoseconds);
    bool measuresNextFrame() const noexcept;

    uint64_t frames() const noexcept;
    const SampleWindow& periods() const noexcept;
    const SampleWindow& renders() const noexcept;
    const SampleWindow& gpus() const noexcept;

   private:
    bool measured(uint64_t frame) const noexcept;
    bool periodPerturbed(uint64_t frame) const noexcept;
  };
}
