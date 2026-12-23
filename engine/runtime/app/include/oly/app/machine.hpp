#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "oly/app/state.hpp"
#include "oly/core/stable_id.hpp"
#include "oly/ecs/component.hpp"

namespace oly::app {

  // Specialized by generated code for the type of each machine: `qualifiedName` and `states`, a
  // std::array<std::string_view, N> of the qualified names of its states, in order. The type is also the machine's scope tag.
  template <class M>
  struct MachineDefinition;

  namespace detail {

    Machine registerMachine(core::StableId stableId, std::string_view qualifiedName, std::span<const std::string_view> states, ecs::ComponentId scopeTag);

  }

  // Resolves the machine of type M once, registering its states and its scope tag.
  template <class M>
  Machine machineOf() {
    static const Machine machine = detail::registerMachine(core::stableIdOf(MachineDefinition<M>::qualifiedName), MachineDefinition<M>::qualifiedName, MachineDefinition<M>::states, ecs::componentId<M>());
    return machine;
  }

  std::string_view machineName(Machine machine);
  std::string_view stateName(State state);
  uint32_t machineStateCount(Machine machine);
  ecs::ComponentId machineScopeTag(Machine machine);
  std::optional<State> findState(core::StableId stableId) noexcept;
  std::optional<Machine> findMachine(core::StableId stableId) noexcept;

}
