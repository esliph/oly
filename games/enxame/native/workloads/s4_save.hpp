#pragma once

#include <array>
#include <cstdint>

#include "s1_horde.hpp"
#include "s2_factory.hpp"
#include "workload.hpp"

namespace enxame::workloads {
  // S4 saves and restores the worlds of S1 and S2, each run to the end of its own warmup. Its sizes are S1's, and the
  // factory is always S2's size. The seed and the run length of S4 itself are the sample taken: one save, one restore.
  inline constexpr uint64_t S4Seed = S1Seed;
  inline constexpr std::array<uint32_t, 3> S4Sizes = S1Sizes;
  inline constexpr RunLength S4Run{0, 1};
  inline constexpr uint32_t S4FactorySize = S2Sizes[0];
}
