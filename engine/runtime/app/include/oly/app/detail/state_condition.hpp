#pragma once

#include <algorithm>
#include <vector>

#include "oly/app/state.hpp"

namespace oly::app::detail {

  // The machine must be active in one of the states of the mask.
  struct StateCondition {
    MachineId machine;
    StateMask mask;
  };

  // Sound only while no state changes during a phase run: every system of one run has to see the same states.
  inline bool neverCoincide(const std::vector<StateCondition>& first, const std::vector<StateCondition>& second) noexcept {
    return std::ranges::any_of(first, [&second](const StateCondition& condition) {
      return std::ranges::any_of(second, [&condition](const StateCondition& other) { return other.machine == condition.machine && (other.mask & condition.mask) == 0; });
    });
  }

}
