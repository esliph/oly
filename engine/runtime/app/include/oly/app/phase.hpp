#pragma once

#include <cstdint>
#include <string_view>

#include "oly/core/type_name.hpp"

namespace oly::app {

  using PhaseId = uint32_t;

  enum class ScheduleKind : uint8_t { FixedStep,
                                      Frame,
                                      Rebuild,
                                      Extraction };

  // Schedule tags: a phase runs in the fixed step, in the frame (the render phases), in the rebuild, which runs once, on the first
  // frame call, or in the extraction, which fills the snapshots the render phases read, once per frame before them.
  struct FixedStep {};
  struct Frame {};
  struct Rebuild {};
  struct Extraction {};

  // The built-in phases, marker types like the ones a plugin adds.
  struct UpdateBefore {};
  struct Update {};
  struct UpdateAfter {};
  struct Render {};
  struct RebuildDerived {};
  struct ExtractBefore {};
  struct Extract {};

  using ScheduleKey = uint32_t;

  namespace detail {

    ScheduleKey registerSchedule(std::string_view name);
    std::string_view scheduleName(ScheduleKey key);

  }

  // Dense per process, shared by phases and sets (a type is one or the other), and not for persisting.
  template <class T>
  ScheduleKey scheduleKey() {
    static const ScheduleKey key = detail::registerSchedule(core::typeName<T>());
    return key;
  }

}
