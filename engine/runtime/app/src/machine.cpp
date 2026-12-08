#include "oly/app/machine.hpp"

#include <string>
#include <unordered_map>
#include <vector>

#include "oly/core/assert.hpp"
#include "oly/core/id_registry.hpp"

namespace oly::app {
  namespace {
    struct MachineRecord {
      std::string name;
      std::vector<std::string> states;
      ecs::ComponentId scopeTag;
    };

    struct MachineRegistry {
      core::IdRegistry ids;
      std::vector<MachineRecord> records; // [MachineId - 1]
      std::unordered_map<core::StableId, State> statesByStableId;
    };

    MachineRegistry& registry() {
      static MachineRegistry instance;
      return instance;
    }

    const MachineRecord& recordOf([[maybe_unused]] const char* operation, Machine machine) {
      const MachineRegistry& machines = registry();
      OLY_ASSERT(machine.id >= 1 && machine.id <= machines.records.size(), "%s: machine id %u is not resolved (%zu resolved)", operation, machine.id, machines.records.size());

      return machines.records[machine.id - 1];
    }
  }

  namespace detail {
    Machine registerMachine(core::StableId stableId, std::string_view qualifiedName, std::span<const std::string_view> states, ecs::ComponentId scopeTag) {
      OLY_ASSERT(!states.empty() && states.size() <= MaxStatesPerMachine, "registerMachine: machine \"%.*s\" has %zu states; use 1 to %u", static_cast<int>(qualifiedName.size()), qualifiedName.data(), states.size(), MaxStatesPerMachine);

      MachineRegistry& machines = registry();
      const uint32_t previousCount = machines.ids.count();
      const MachineId id = machines.ids.resolve(stableId, qualifiedName);

      if (id <= previousCount) {
        return Machine{id};
      }

      MachineRecord record{std::string(qualifiedName), {}, scopeTag};

      for (std::size_t index = 0; index < states.size(); ++index) {
        record.states.emplace_back(states[index]);
        [[maybe_unused]] const auto [position, inserted] = machines.statesByStableId.emplace(core::stableIdOf(states[index]), State{id, static_cast<uint32_t>(index)});

        OLY_ASSERT(inserted, "registerMachine: state \"%.*s\" of machine \"%.*s\" shares its stable id with another state", static_cast<int>(states[index].size()), states[index].data(), static_cast<int>(qualifiedName.size()), qualifiedName.data());
      }

      machines.records.push_back(std::move(record));

      return Machine{id};
    }
  }

  std::string_view machineName(Machine machine) {
    return recordOf("machineName", machine).name;
  }

  std::string_view stateName(State state) {
    const MachineRecord& record = recordOf("stateName", Machine{state.machine});
    OLY_ASSERT(state.index < record.states.size(), "stateName: state %u is out of range for machine \"%s\" (%zu states)", state.index, record.name.c_str(), record.states.size());

    return record.states[state.index];
  }

  uint32_t machineStateCount(Machine machine) {
    return static_cast<uint32_t>(recordOf("machineStateCount", machine).states.size());
  }

  ecs::ComponentId machineScopeTag(Machine machine) {
    return recordOf("machineScopeTag", machine).scopeTag;
  }

  std::optional<State> findState(core::StableId stableId) noexcept {
    const MachineRegistry& machines = registry();
    const auto found = machines.statesByStableId.find(stableId);

    if (found == machines.statesByStableId.end()) {
      return std::nullopt;
    }

    return found->second;
  }

  std::optional<Machine> findMachine(core::StableId stableId) noexcept {
    const uint32_t id = registry().ids.find(stableId);

    if (id == core::UnresolvedId) {
      return std::nullopt;
    }

    return Machine{id};
  }
}
