#pragma once

#include <cstdint>
#include <string_view>

#include "oly/app/phase.hpp"
#include "oly/app/system.hpp"

namespace oly::app {

  // start and end count from the setTimingEnabled(true) call. A system that ran may measure 0 ns: the clock is coarse on MinGW under
  // Wine and on WASM.
  struct SystemTiming {
    SystemId system;
    std::string_view name;
    PhaseId phase;
    std::string_view phaseName;
    bool ran; // false when the pause or the system's states skipped it
    uint64_t nanoseconds; // end - start
    uint32_t thread; // of the pool; 0 is the thread that called into it: the frame thread, or the simulation thread with the pipeline on
    uint64_t startNanoseconds;
    uint64_t endNanoseconds;
    uint32_t blocks; // of its parallel queries in this run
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
    uint64_t startNanoseconds;
    uint64_t endNanoseconds;
  };

  struct StepTiming {
    uint64_t startNanoseconds;
    uint64_t endNanoseconds;
  };

  // Bounds of one frame on the setTimingEnabled clock. steps is the number of fixed steps that ran in this frame (pipeline off)
  // or that this frame joined at its start (pipeline on), and zero when there were none; the other fields are zero then too.
  struct FrameTiming {
    uint32_t steps;
    uint64_t stepsStartNanoseconds;
    uint64_t stepsEndNanoseconds;
    uint64_t extractStartNanoseconds;
    uint64_t extractEndNanoseconds;
    uint64_t renderStartNanoseconds;
    uint64_t renderEndNanoseconds;
  };

}
