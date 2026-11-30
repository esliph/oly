#pragma once

#include "oly/app/machine.hpp"
#include "oly/app/state.hpp"

namespace oly::app {
  class Engine;

  namespace detail {
    // OLY_ASSERT when `state` belongs to another machine than `expected`; otherwise Engine::requestState.
    void requestMachineState(Engine& engine, Machine expected, State state);
  }

  // A system parameter that requests a state of machine M, declared as a write of its own resource: two systems that request
  // two machines in one phase need no order, two that request one machine do.
  template <class M>
  class StateRequest {
   private:
    Engine* engine_;

   public:
    explicit StateRequest(Engine& engine) noexcept
      : engine_(&engine) {}

    // The last request before stage 5 of the step wins, as Engine::requestState.
    void request(State state) {
      detail::requestMachineState(*engine_, machineOf<M>(), state);
    }
  };

  // The Engine's own control, reachable from a system as a resource: `Res<PauseRequest>`. Each Engine owns one, so a system
  // reaches the control of the Engine that runs it.
  class PauseRequest {
   private:
    bool requested_ = false;

   public:
    // Requests in the middle of a step take effect from the next fixed step on.
    void pause() noexcept {
      requested_ = true;
    }
    void resume() noexcept {
      requested_ = false;
    }
    bool requested() const noexcept {
      return requested_;
    }
  };
}
