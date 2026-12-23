#pragma once

#include <cstdint>
#include <string_view>

namespace oly::app {

  class StateContext;

  // Per process, from 1. 0 is an unresolved handle.
  using MachineId = uint32_t;
  // One bit per state of one machine, hence the maximum of 32 states per machine.
  using StateMask = uint32_t;
  using StateHookId = uint32_t;

  inline constexpr uint32_t MaxStatesPerMachine = 32;
  inline constexpr uint32_t NoStateIndex = 0xFFFFFFFFu;

  struct Machine {
    MachineId id;

    constexpr bool operator==(const Machine&) const noexcept = default;
  };

  struct State {
    MachineId machine;
    uint32_t index; // NoStateIndex: the machine is not active

    constexpr bool operator==(const State&) const noexcept = default;
  };

  using StateHookFunction = void (*)(StateContext& context);

  // nullptr if the name does not exist.
  StateHookFunction findNamedStateHook(std::string_view name) noexcept;

  struct NamedStateHookRegistration {
    NamedStateHookRegistration(std::string_view name, StateHookFunction function);
  };

}

#define OLY_STATE_HOOK(name)                                                          \
  void name(oly::app::StateContext& context);                                         \
  static const oly::app::NamedStateHookRegistration name##Registration(#name, &name); \
  void name([[maybe_unused]] oly::app::StateContext& context)
