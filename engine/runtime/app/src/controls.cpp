#include "oly/app/controls.hpp"

#include "oly/app/engine.hpp"
#include "oly/core/assert.hpp"

namespace oly::app {

  namespace detail {

    void requestMachineState(Engine& engine, [[maybe_unused]] Machine expected, State state) {
      OLY_ASSERT(state.machine == expected.id, "request: state \"{}\" is of machine \"{}\", not of the machine \"{}\" of this StateRequest", stateName(state), machineName(Machine{state.machine}), machineName(expected));

      engine.requestState(state);
    }

  }

}
