#pragma once

#include <cstdint>
#include <string_view>

#include "oly/app/phase.hpp"
#include "oly/app/system.hpp"

namespace oly::app {
  // ran is false when the pause or the system's states skipped it. A system that ran may measure 0 ns: the clock is
  // coarse on MinGW under Wine and on WASM. start and end count nanoseconds from the setTimingEnabled(true) call;
  // nanoseconds is end - start. thread is the pool thread that ran the system (0 is the frame thread) and blocks the
  // blocks of its parallel queries in this run (0 for a system with none).
  struct SystemTiming {
    SystemId system;
    std::string_view name;
    PhaseId phase;
    std::string_view phaseName;
    bool ran;
    uint64_t nanoseconds;
    uint32_t thread;
    uint64_t startNanoseconds;
    uint64_t endNanoseconds;
    uint32_t blocks;
  };

  // One per thread that took blocks of the system's parallel queries in its last run: from its first block's start to its
  // last block's end, summed over the system's parallel queries.
  struct BlockTiming {
    uint32_t thread;
    uint64_t startNanoseconds;
    uint64_t endNanoseconds;
    uint32_t blocks;
  };

  struct FlushTiming {
    PhaseId phase;
    std::string_view phaseName;
    uint64_t nanoseconds;
  };
}
