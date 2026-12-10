#include <algorithm>
#include <string>

#include "oly/app/engine.hpp"
#include "oly/app/machine.hpp"
#include "oly/app/state_context.hpp"
#include "oly/core/assert.hpp"

namespace oly::app {
  void Engine::declareMachine(Machine machine) {
    [[maybe_unused]] const std::string_view name = machineName(machine);
    OLY_ASSERT(!inFrame(), "declareMachine: machine \"%.*s\" declared during frame", static_cast<int>(name.size()), name.data());
    OLY_ASSERT(!registrationClosed_, "declareMachine: machine \"%.*s\" declared after the first frame", static_cast<int>(name.size()), name.data());

    const uint32_t count = machineStateCount(machine);

    if (machine.id >= machines_.size()) {
      machines_.resize(machine.id + 1);
      requestedStates_.resize(machine.id + 1, NoStateIndex);
      appliedRequests_.resize(machine.id + 1, NoStateIndex);
      machineStates_.current.resize(machine.id + 1, NoStateIndex);
    }

    MachineEntry& entry = machines_[machine.id];
    OLY_ASSERT(!entry.declared, "declareMachine: machine \"%.*s\" already declared", static_cast<int>(name.size()), name.data());

    entry.declared = true;
    entry.stateCount = count;
    entry.enterHooks.resize(count);
    entry.exitHooks.resize(count);
    entry.children.resize(count);
    declaredMachines_.push_back(machine.id);
  }

  void Engine::bindSubMachine(Machine child, State parentState) {
    OLY_ASSERT(!registrationClosed_, "bindSubMachine: binding after the first frame");
    checkMachine("bindSubMachine", child);
    checkState("bindSubMachine", parentState);

    machines_[child.id].bindings.push_back(parentState);
  }

  void Engine::requestState(State state) {
    waitForSimulation();
    checkState("requestState", state);

    requestedStates_[state.machine] = state.index;
  }

  State Engine::state(Machine machine) const {
    waitForSimulation();
    checkMachine("state", machine);

    return State{machine.id, machineStates_.current[machine.id]};
  }

  StateHookId Engine::onEnter(State state, std::string_view name, StateHookFunction function, void* userData) {
    return addStateHook("onEnter", true, state, name, function, userData);
  }

  StateHookId Engine::onExit(State state, std::string_view name, StateHookFunction function, void* userData) {
    return addStateHook("onExit", false, state, name, function, userData);
  }

  void Engine::setSystemStates(SystemId system, std::initializer_list<State> states) {
    waitForSimulation();
    OLY_ASSERT(!inFrame(), "setSystemStates: state restriction during frame");
    OLY_ASSERT(system < systems_.size(), "setSystemStates: system=%u out of range (%zu systems)", system, systems_.size());

    systemEntry(system).conditions = conditionsOf("setSystemStates", states);
  }

  void Engine::setSystemStateMask(SystemId system, Machine machine, StateMask mask) {
    waitForSimulation();
    OLY_ASSERT(!inFrame(), "setSystemStates: state restriction during frame");
    OLY_ASSERT(system < systems_.size(), "setSystemStates: system=%u out of range (%zu systems)", system, systems_.size());
    checkStateMask("setSystemStates", machine, mask);

    setCondition(systemEntry(system).conditions, machine, mask);
  }

  void Engine::setHandlerStates(HandlerId handler, std::initializer_list<State> states) {
    waitForSimulation();
    OLY_ASSERT(!inFrame(), "setHandlerStates: state restriction during frame");
    OLY_ASSERT(handler < handlerLocations_.size(), "setHandlerStates: handler=%u out of range (%zu handlers)", handler, handlerLocations_.size());

    const auto [type, position] = handlerLocations_[handler];
    handlers_[type][position].conditions = conditionsOf("setHandlerStates", states);
  }

  void Engine::setHandlerStateMask(HandlerId handler, Machine machine, StateMask mask) {
    waitForSimulation();
    OLY_ASSERT(!inFrame(), "setHandlerStates: state restriction during frame");
    OLY_ASSERT(handler < handlerLocations_.size(), "setHandlerStates: handler=%u out of range (%zu handlers)", handler, handlerLocations_.size());
    checkStateMask("setHandlerStates", machine, mask);

    const auto [type, position] = handlerLocations_[handler];
    setCondition(handlers_[type][position].conditions, machine, mask);
  }

  // Every root machine enters its first state when registration closes, with its onEnter hooks and its cascade. A root machine
  // that restore already set stays where it is.
  void Engine::startRootMachines() {
    for (const MachineId id : machineOrder_) {
      if (machines_[id].root && machineStates_.current[id] == NoStateIndex) {
        enterMachine(id, 0, NoStateIndex);
      }
    }
  }

  // The machines are applied in tree order, so a parent request goes before its children, and a request to a machine that
  // stopped (or has not started) in the same step is discarded.
  void Engine::applyStateTransition() {
    appliedRequests_ = requestedStates_;
    std::fill(requestedStates_.begin(), requestedStates_.end(), NoStateIndex);

    bool changed = false;

    for (const MachineId id : machineOrder_) {
      const uint32_t request = appliedRequests_[id];

      if (machineStates_.current[id] == NoStateIndex) {
        continue;
      }

      if (request != NoStateIndex) {
        transitionMachine(id, request);
        changed = true;
      }
    }

    if (changed) {
      dispatchEvents();
    }
  }

  // Enters the machine, then the machines bound under the state it enters.
  void Engine::enterMachine(MachineId machine, uint32_t to, uint32_t from) {
    appliedRequests_[machine] = NoStateIndex;
    machineStates_.current[machine] = to;
    runStateHooks(machines_[machine].enterHooks[to], State{machine, from}, State{machine, to}, true);

    const std::vector<MachineId>& children = machines_[machine].children[to];

    for (std::size_t index = 0; index < children.size(); ++index) {
      enterMachine(children[index], 0, NoStateIndex);
    }
  }

  // Stops the machines bound under its state first, then runs its own exit hooks.
  void Engine::stopMachine(MachineId machine) {
    const uint32_t current = machineStates_.current[machine];

    if (current == NoStateIndex) {
      return;
    }

    const std::vector<MachineId>& children = machines_[machine].children[current];

    for (std::size_t index = 0; index < children.size(); ++index) {
      stopMachine(children[index]);
    }

    runStateHooks(machines_[machine].exitHooks[current], State{machine, current}, State{machine, NoStateIndex}, false);
    clearMachineScope(machine);
    machineStates_.current[machine] = NoStateIndex;
    appliedRequests_[machine] = NoStateIndex;
  }

  void Engine::transitionMachine(MachineId machine, uint32_t to) {
    const uint32_t from = machineStates_.current[machine];
    const std::vector<MachineId>& children = machines_[machine].children[from];

    for (std::size_t index = 0; index < children.size(); ++index) {
      stopMachine(children[index]);
    }

    runStateHooks(machines_[machine].exitHooks[from], State{machine, from}, State{machine, to}, false);

    clearMachineScope(machine);
    enterMachine(machine, to, from);
  }

  void Engine::buildMachineTree(std::vector<std::string>& errors) {
    const std::size_t errorsBefore = errors.size();

    for (const MachineId id : declaredMachines_) {
      const std::vector<State>& bindings = machines_[id].bindings;
      machines_[id].root = bindings.empty();

      for (const State& binding : bindings) {
        if (binding.machine != bindings.front().machine) {
          errors.push_back("machine \"" + std::string(machineName(Machine{id})) + "\" is bound under two parents, \"" + std::string(machineName(Machine{bindings.front().machine})) + "\" and \"" + std::string(machineName(Machine{binding.machine})) + "\"");
          break;
        }
      }
    }

    if (errors.size() != errorsBefore) {
      return;
    }

    std::vector<bool> inCycle(machines_.size(), false);

    for (const MachineId start : declaredMachines_) {
      std::vector<MachineId> chain{start};
      MachineId current = start;

      while (!machines_[current].root && !inCycle[current]) {
        current = machines_[current].bindings.front().machine;

        if (current == start) {
          std::string text;

          for (const MachineId member : chain) {
            inCycle[member] = true;
            text += std::string(machineName(Machine{member})) + " -> ";
          }

          errors.push_back("machines bound in a cycle: " + text + std::string(machineName(Machine{start})));
          break;
        }

        if (std::find(chain.begin(), chain.end(), current) != chain.end()) {
          break;
        }

        chain.push_back(current);
      }
    }

    if (errors.size() != errorsBefore) {
      return;
    }

    for (const MachineId id : declaredMachines_) {
      for (const State& binding : machines_[id].bindings) {
        std::vector<MachineId>& siblings = machines_[binding.machine].children[binding.index];

        if (std::find(siblings.begin(), siblings.end(), id) == siblings.end()) {
          siblings.push_back(id);
        }
      }
    }

    machineOrder_.clear();

    // A parent before its children: the roots in declaration order, each followed by what is bound under its states.
    auto append = [this](auto&& self, MachineId id) -> void {
      machineOrder_.push_back(id);

      for (const std::vector<MachineId>& children : machines_[id].children) {
        for (const MachineId child : children) {
          self(self, child);
        }
      }
    };

    for (const MachineId id : declaredMachines_) {
      if (machines_[id].root) {
        append(append, id);
      }
    }
  }

  ecs::ComponentId Engine::scopeTagOf(const char* operation, Machine machine) const {
    checkMachine(operation, machine);
    OLY_ASSERT(machineStates_.current[machine.id] != NoStateIndex, "%s: machine \"%.*s\" is not active", operation, static_cast<int>(machineName(machine).size()), machineName(machine).data());

    return machineScopeTag(machine);
  }

  void Engine::clearMachineScope(MachineId machine) {
    if (scopedQueries_.size() <= machine) {
      scopedQueries_.resize(machines_.size(), nullptr);
    }

    if (scopedQueries_[machine] == nullptr) {
      scopedQueries_[machine] = &world_.queryById(ecs::QueryByIdSpec{.with = {machineScopeTag(Machine{machine})}});
    }

    scopedEntities_.clear();
    scopedQueries_[machine]->eachBlock([this](const ecs::BlockById& block) {
      const std::span<const ecs::Entity> entities = block.entities();
      scopedEntities_.insert(scopedEntities_.end(), entities.begin(), entities.end());
    });

    for (const ecs::Entity entity : scopedEntities_) {
      // An on remove observer of an earlier entity may already have destroyed this one.
      if (world_.isAlive(entity)) {
        world_.destroy(entity);
      }
    }

    scheduler_.queue_.cancelScoped(machine);
  }

  void Engine::checkMachine([[maybe_unused]] const char* operation, [[maybe_unused]] Machine machine) const {
    OLY_ASSERT(machine.id != 0, "%s: machine id 0 is unresolved (a handle read before its initialization)", operation);
    OLY_ASSERT(machine.id < machines_.size() && machines_[machine.id].declared, "%s: machine \"%.*s\" is not declared in this Engine", operation, static_cast<int>(machineName(machine).size()), machineName(machine).data());
  }

  void Engine::checkState(const char* operation, [[maybe_unused]] State state) const {
    checkMachine(operation, Machine{state.machine});
    OLY_ASSERT(state.index < machines_[state.machine].stateCount, "%s: state=%u out of range for machine \"%.*s\" (%u states)", operation, state.index, static_cast<int>(machineName(Machine{state.machine}).size()), machineName(Machine{state.machine}).data(), machines_[state.machine].stateCount);
  }

  void Engine::checkStateMask(const char* operation, Machine machine, [[maybe_unused]] StateMask mask) const {
    checkMachine(operation, machine);

    [[maybe_unused]] const uint32_t count = machines_[machine.id].stateCount;
    OLY_ASSERT(count == MaxStatesPerMachine || (mask >> count) == 0, "%s: mask 0x%x with a state that machine \"%.*s\" does not declare (%u states)", operation, mask, static_cast<int>(machineName(machine).size()), machineName(machine).data(), count);
  }

  std::vector<Engine::StateCondition> Engine::conditionsOf(const char* operation, std::initializer_list<State> states) const {
    std::vector<StateCondition> conditions;

    for (const State state : states) {
      checkState(operation, state);

      auto found = std::find_if(conditions.begin(), conditions.end(), [&state](const StateCondition& condition) { return condition.machine == state.machine; });

      if (found == conditions.end()) {
        conditions.push_back(StateCondition{state.machine, 0});
        found = conditions.end() - 1;
      }

      found->mask |= StateMask{1} << state.index;
    }

    return conditions;
  }

  void Engine::setCondition(std::vector<StateCondition>& conditions, Machine machine, StateMask mask) {
    conditions.erase(std::remove_if(conditions.begin(), conditions.end(), [machine](const StateCondition& condition) { return condition.machine == machine.id; }), conditions.end());

    if (mask != 0) {
      conditions.push_back(StateCondition{machine.id, mask});
    }
  }

  StateHookId Engine::addStateHook(const char* operation, bool entering, State state, std::string_view name, StateHookFunction function, void* userData) {
    waitForSimulation();
    OLY_ASSERT(!inFrame(), "%s: hook \"%.*s\" registered during frame", operation, static_cast<int>(name.size()), name.data());
    checkState(operation, state);

    const StateHookId id = stateHookCount_++;
    MachineEntry& entry = machines_[state.machine];
    (entering ? entry.enterHooks : entry.exitHooks)[state.index].push_back(StateHookEntry{function, userData, std::string(name), id});

    return id;
  }

  void Engine::runStateHooks(const std::vector<StateHookEntry>& hooks, State from, State to, bool entering) {
    for (const StateHookEntry& hook : hooks) {
      StateContext context(*this, world_, hook.id, hook.name, hook.userData, from, to, entering);
      hook.function(context);
    }
  }
}
