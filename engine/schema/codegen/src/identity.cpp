#include <map>
#include <sstream>
#include <string>

#include "oly/schema/schema.hpp"

namespace oly::schema {
  std::string qualifiedName(std::string_view namespaceName, std::string_view name) {
    return std::string(namespaceName) + "::" + std::string(name);
  }

  std::string cppNamespace(const PluginInfo& plugin) {
    return plugin.engine ? "oly::" + plugin.name : plugin.name;
  }

  void checkStableIds(const Schema& schema, core::StableId (*hash)(std::string_view)) {
    std::map<core::StableId, std::string> qualifiedNameById;
    const SourceLocation unknownLocation{};

    auto check = [&](std::string_view namespaceName, std::string_view name) {
      const std::string qualified = qualifiedName(namespaceName, name);
      const core::StableId stableId = hash(qualified);

      if (stableId == core::NoStableId) {
        throw SchemaError(schema.fileName, unknownLocation, "\"" + qualified + "\" has the stable id 0, which means no id");
      }

      const auto [found, inserted] = qualifiedNameById.try_emplace(stableId, qualified);

      if (!inserted) {
        std::ostringstream id;
        id << std::hex << stableId;
        throw SchemaError(schema.fileName, unknownLocation, "\"" + found->second + "\" and \"" + qualified + "\" share the stable id 0x" + id.str());
      }
    };

    for (const std::vector<Type>* group : {&schema.types, &schema.events, &schema.structs, &schema.enums, &schema.resources, &schema.assets}) {
      for (const Type& type : *group) {
        check(type.namespaceName, type.name);
      }
    }

    for (const Action& action : schema.actions) {
      check(action.namespaceName, action.name);
    }

    for (const Machine& machine : schema.machines) {
      check(machine.namespaceName, machine.name);

      for (const MachineState& state : machine.states) {
        check(machine.namespaceName, state.name);
      }
    }
  }
}
