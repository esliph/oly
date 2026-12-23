#include "oly/schema_typescript/typescript_emitter.hpp"

#include <algorithm>
#include <format>
#include <set>
#include <string>
#include <string_view>

namespace oly::schema_typescript {

  namespace {

    // Names that pass the .oly rules but cannot be a TypeScript `export const`: reserved words that C++ allows, and the
    // constructors the generated module imports.
    constexpr std::string_view unavailableNames[] = {
      "arguments", "await", "debugger", "eval", "extends", "finally", "function", "implements", "import", "in", "instanceof",
      "interface", "let", "null", "package", "super", "typeof", "var", "with", "yield",
      "actionType", "arrayOf", "componentType", "enumType", "eventType", "machineType", "namespaceOf", "resourceType", "stateType", "structType", "tagType"};

    struct Constants {
      std::string lines;
      std::vector<std::string> names;
      std::set<std::string_view> constructors{"namespaceOf"};
      std::set<std::string> foreignNamespaces;
    };

    template <typename Entry>
    void checkName(const oly::schema::Schema& schema, std::string_view what, const Entry& entry) {
      const bool isUnavailable = std::find(std::begin(unavailableNames), std::end(unavailableNames), entry.name) != std::end(unavailableNames);

      if (isUnavailable) {
        throw oly::schema::SchemaError(schema.fileName, entry.location, std::string(what) + " \"" + entry.name + "\" cannot be a TypeScript constant: it is a reserved word or a name the generated module imports");
      }
    }

    std::string stableIdLiteral(oly::core::StableId stableId) {
      return std::format("0x{:x}n", stableId);
    }

    // A handle names its asset by its qualified name, since an asset has no constant. A type of another namespace is reached
    // through `$<namespace>`, the name importLines gives that module.
    std::string fieldSpec(Constants& constants, std::string_view namespaceName, const oly::schema::Field& field) {
      std::string element = "\"" + std::string(oly::schema::scalarTypeName(field.scalar)) + "\"";

      if (field.kind == oly::schema::FieldKind::Handle) {
        element = "{ kind: \"handle\", asset: \"" + oly::schema::qualifiedName(field.typeNamespace, field.typeName) + "\" }";
      } else if (field.kind != oly::schema::FieldKind::Scalar) {
        if (field.typeNamespace == namespaceName) {
          element = field.typeName;
        } else {
          element = "$" + field.typeNamespace + "." + field.typeName;
          constants.foreignNamespaces.insert(field.typeNamespace);
        }
      }

      if (field.arrayLength == 0) {
        return element;
      }

      constants.constructors.insert("arrayOf");

      return "arrayOf(" + element + ", " + std::to_string(field.arrayLength) + ")";
    }

    std::string fieldTypes(Constants& constants, std::string_view namespaceName, const std::vector<oly::schema::Field>& fields) {
      std::string text;

      for (const oly::schema::Field& field : fields) {
        text += (text.empty() ? "" : ", ") + field.name + ": " + fieldSpec(constants, namespaceName, field);
      }

      return "{ " + text + " }";
    }

    std::string fieldOffsets(const std::vector<oly::schema::Field>& fields) {
      std::string text;

      for (const oly::schema::Field& field : fields) {
        text += (text.empty() ? "" : ", ") + field.name + ": " + std::to_string(field.offset);
      }

      return "{ " + text + " }";
    }

    template <typename Entry>
    std::string identityArguments(const Entry& entry) {
      return "\"" + oly::schema::qualifiedName(entry.namespaceName, entry.name) + "\", " + stableIdLiteral(entry.stableId);
    }

    void addConstant(Constants& constants, std::string_view constructor, const std::string& name, const std::string& arguments) {
      constants.lines += "export const " + name + " = " + std::string(constructor) + "(" + arguments + ");\n";
      constants.names.push_back(name);
      constants.constructors.insert(constructor);
    }

    void addFieldedType(Constants& constants, std::string_view namespaceName, std::string_view constructor, const oly::schema::Type& type) {
      const std::string hasPadding = type.hasPadding ? "true" : "false";
      const std::string layout = "{ size: " + std::to_string(type.layout.size) + ", alignment: " + std::to_string(type.layout.alignment) + ", hasPadding: " + hasPadding + ", offsets: " + fieldOffsets(type.fields) + " }";
      const std::string arguments = identityArguments(type) + ", " + fieldTypes(constants, namespaceName, type.fields) + ", " + layout;

      addConstant(constants, constructor, type.name, arguments);
    }

    std::string importLines(const Constants& constants) {
      std::string names;

      for (const std::string_view constructor : constants.constructors) {
        names += (names.empty() ? "" : ", ") + std::string(constructor);
      }

      std::string lines = "import { " + names + " } from \"@oly/core/generated\";\n";

      for (const std::string& foreignNamespace : constants.foreignNamespaces) {
        lines += "import * as $" + foreignNamespace + " from \"./" + foreignNamespace + ".generated.js\";\n";
      }

      return lines;
    }

    // In source order: later declarations use the enums and structs.
    std::vector<const oly::schema::Type*> dataTypesOf(const oly::schema::Schema& schema, std::string_view namespaceName) {
      std::vector<const oly::schema::Type*> types;

      for (const std::vector<oly::schema::Type>* group : {&schema.structs, &schema.enums}) {
        for (const oly::schema::Type& type : *group) {
          if (type.namespaceName == namespaceName) {
            types.push_back(&type);
          }
        }
      }

      std::sort(types.begin(), types.end(), [](const oly::schema::Type* left, const oly::schema::Type* right) static {
        if (left->location.line != right->location.line) {
          return left->location.line < right->location.line;
        }

        return left->location.column < right->location.column;
      });

      return types;
    }

    void addDataType(Constants& constants, std::string_view namespaceName, const oly::schema::Type& type) {
      if (type.kind != oly::schema::TypeKind::Enum) {
        addFieldedType(constants, namespaceName, "structType", type);
        return;
      }

      std::string valueNames;

      for (const oly::schema::EnumValue& value : type.values) {
        valueNames += (valueNames.empty() ? "" : ", ") + std::string("\"") + value.name + "\"";
      }

      const std::string storage(oly::schema::scalarTypeName(type.storage));
      const std::string arguments = identityArguments(type) + ", \"" + storage + "\", [" + valueNames + "]";

      addConstant(constants, "enumType", type.name, arguments);
    }

    void addMachine(Constants& constants, const oly::schema::Machine& machine) {
      std::string stateNames;

      for (const oly::schema::MachineState& state : machine.states) {
        stateNames += (stateNames.empty() ? "" : ", ") + std::string("\"") + oly::schema::qualifiedName(machine.namespaceName, state.name) + "\"";
      }

      addConstant(constants, "machineType", machine.name, identityArguments(machine) + ", [" + stateNames + "]");

      for (std::size_t index = 0; index < machine.states.size(); ++index) {
        const oly::schema::MachineState& state = machine.states[index];
        const std::string name = oly::schema::qualifiedName(machine.namespaceName, state.name);
        const std::string arguments = "\"" + name + "\", " + stableIdLiteral(state.stableId) + ", " + machine.name + ", " + std::to_string(index);

        addConstant(constants, "stateType", state.name, arguments);
      }
    }

    // Empty when the namespace declares nothing.
    std::string emitNamespace(const oly::schema::Schema& schema, std::string_view namespaceName) {
      Constants constants;

      for (const oly::schema::Type* type : dataTypesOf(schema, namespaceName)) {
        addDataType(constants, namespaceName, *type);
      }

      for (const oly::schema::Type& type : schema.types) {
        if (type.namespaceName != namespaceName) {
          continue;
        }

        if (type.kind == oly::schema::TypeKind::Tag) {
          addConstant(constants, "tagType", type.name, identityArguments(type));
        } else {
          addFieldedType(constants, namespaceName, "componentType", type);
        }
      }

      for (const oly::schema::Type& resource : schema.resources) {
        if (resource.namespaceName == namespaceName) {
          addFieldedType(constants, namespaceName, "resourceType", resource);
        }
      }

      for (const oly::schema::Type& event : schema.events) {
        if (event.namespaceName == namespaceName) {
          addFieldedType(constants, namespaceName, "eventType", event);
        }
      }

      for (const oly::schema::Action& action : schema.actions) {
        if (action.namespaceName == namespaceName) {
          const std::string kind(oly::schema::actionKindName(action.kind));

          addConstant(constants, "actionType", action.name, identityArguments(action) + ", \"" + kind + "\"");
        }
      }

      for (const oly::schema::Machine& machine : schema.machines) {
        if (machine.namespaceName == namespaceName) {
          addMachine(constants, machine);
        }
      }

      if (constants.names.empty()) {
        return "";
      }

      std::string entries;

      for (const std::string& name : constants.names) {
        entries += (entries.empty() ? "" : ", ") + name;
      }

      return "// Generated by oly-schema: do not edit.\n" + importLines(constants) + "\n" + constants.lines + "\nexport default namespaceOf(\"" + std::string(namespaceName) + "\", [" + entries + "]);\n";
    }

    std::vector<oly::schema::EmittedFile> emitFiles(const oly::schema::Schema& schema, const std::filesystem::path& target) {
      return emitTypescript(schema, target);
    }

    [[maybe_unused]] const bool registered = oly::schema::registerEmitter({"ts", &emitFiles});

  }

  std::vector<oly::schema::EmittedFile> emitTypescript(const oly::schema::Schema& schema, const std::filesystem::path& directory) {
    for (const oly::schema::Action& action : schema.actions) {
      checkName(schema, "action", action);
    }

    for (const oly::schema::Machine& machine : schema.machines) {
      checkName(schema, "machine", machine);

      for (const oly::schema::MachineState& state : machine.states) {
        checkName(schema, "state", state);
      }
    }

    std::vector<std::string> namespaceNames;

    for (const oly::schema::PluginInfo& plugin : schema.plugins) {
      namespaceNames.push_back(plugin.name);
    }

    namespaceNames.emplace_back(oly::schema::GameNamespace);

    std::vector<oly::schema::EmittedFile> files;

    for (const std::string& namespaceName : namespaceNames) {
      std::string text = emitNamespace(schema, namespaceName);

      if (!text.empty()) {
        files.push_back({directory / (namespaceName + ".generated.ts"), std::move(text)});
      }
    }

    return files;
  }

}
