#include "oly/app/controls.hpp"

#include "oly/app/engine.hpp"
#include "oly/core/assert.hpp"

namespace oly::app {
  namespace detail {
    void requestMachineState(Engine& engine, [[maybe_unused]] Machine expected, State state) {
      OLY_ASSERT(state.machine == expected.id, "request: state \"%.*s\" is of machine \"%.*s\", not of the machine \"%.*s\" of this StateRequest", static_cast<int>(stateName(state).size()), stateName(state).data(), static_cast<int>(machineName(Machine{state.machine}).size()), machineName(Machine{state.machine}).data(), static_cast<int>(machineName(expected).size()), machineName(expected).data());

      engine.requestState(state);
    }
  }
}
