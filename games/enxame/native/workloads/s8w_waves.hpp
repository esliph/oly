#pragma once

#include <array>
#include <cstdint>

#include "workload.hpp"

namespace enxame::workloads {
  // Frozen at phase 4. S8 repeats the same modifier combinations every wave, so its archetypes stop growing. S8w moves a window over a
  // pool of tags: every wave makes combinations no earlier wave made, so without removal the archetypes grow every wave (row 14).
  inline constexpr uint64_t S8wSeed = 8;
  inline constexpr std::array<uint32_t, 1> S8wSizes{2000};
  inline constexpr RunLength S8wRun{0, 3000};
  inline constexpr WaveParameters S8wWaves{60, 0.5f, 1024.0f};
  inline constexpr uint32_t MutationPoolSize = 64;
  inline constexpr uint32_t MutationWindow = 8;

  static_assert(S8wRun.steps / S8wWaves.stepsPerWave + MutationWindow - 1 <= MutationPoolSize, "S8w: the window must not wrap");
}
