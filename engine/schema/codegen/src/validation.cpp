#include "validation.hpp"

#include <algorithm>
#include <set>
#include <string>

namespace oly::schema {

  namespace {

    // The names become C++ identifiers (struct names, fields, handles).
    constexpr std::string_view cppReservedWords[] = {
      "class", "struct", "int", "float", "double", "char", "long", "short", "unsigned", "signed", "bool", "void", "auto", "return",
      "operator", "template", "namespace", "new", "delete", "this", "default", "case", "switch", "register", "union", "enum", "const",
      "static", "virtual", "public", "private", "protected", "friend", "using", "typename", "do", "if", "else", "for", "while", "goto",
      "break", "continue", "try", "catch", "throw", "true", "false", "nullptr", "sizeof", "alignof", "export", "extern", "inline",
      "mutable", "volatile", "explicit", "concept", "requires", "and", "or", "not", "xor"};

    enum class DeclarationKind { Component,
                                 Tag,
                                 Event,
                                 Struct,
                                 Enum,
                                 Resource,
                                 Asset,
                                 Action,
                                 Machine,
                                 State };

    struct Declaration {
      DeclarationKind kind;
      const Type* type;
      const std::string* name;
      SourceLocation location;
      const oly::schema::Machine* machine = nullptr; // the machine itself or the one a state belongs to
      std::size_t stateIndex = 0;
    };

    bool isLetter(char character, bool upper) {
      return upper ? (character >= 'A' && character <= 'Z') : (character >= 'a' && character <= 'z');
    }

    bool isAlphanumeric(char character) {
      return isLetter(character, true) || isLetter(character, false) || (character >= '0' && character <= '9');
    }

    bool hasShape(std::string_view name, bool upperFirst) {
      return !name.empty() && isLetter(name.front(), upperFirst) && std::all_of(name.begin(), name.end(), isAlphanumeric);
    }

    bool isPascalCase(std::string_view name) {
      return hasShape(name, true);
    }

    bool isCamelCase(std::string_view name) {
      return hasShape(name, false) && std::find(std::begin(cppReservedWords), std::end(cppReservedWords), name) == std::end(cppReservedWords);
    }

    std::string camelCaseMessage(std::string_view what, std::string_view name) {
      return "invalid " + std::string(what) + " \"" + std::string(name) + "\"";
    }

    std::vector<Declaration> inSourceOrder(const Schema& schema) {
      std::vector<Declaration> declarations;

      for (const Type& type : schema.types) {
        declarations.push_back({type.kind == TypeKind::Tag ? DeclarationKind::Tag : DeclarationKind::Component, &type, &type.name, type.location});
      }

      for (const Type& event : schema.events) {
        declarations.push_back({DeclarationKind::Event, &event, &event.name, event.location});
      }

      for (const Type& type : schema.structs) {
        declarations.push_back({DeclarationKind::Struct, &type, &type.name, type.location});
      }

      for (const Type& type : schema.enums) {
        declarations.push_back({DeclarationKind::Enum, &type, &type.name, type.location});
      }

      for (const Type& type : schema.resources) {
        declarations.push_back({DeclarationKind::Resource, &type, &type.name, type.location});
      }

      for (const Type& type : schema.assets) {
        declarations.push_back({DeclarationKind::Asset, &type, &type.name, type.location});
      }

      for (const Action& action : schema.actions) {
        declarations.push_back({DeclarationKind::Action, nullptr, &action.name, action.location});
      }

      for (const oly::schema::Machine& machine : schema.machines) {
        declarations.push_back({DeclarationKind::Machine, nullptr, &machine.name, machine.location, &machine, 0});

        for (std::size_t index = 0; index < machine.states.size(); ++index) {
          declarations.push_back({DeclarationKind::State, nullptr, &machine.states[index].name, machine.states[index].location, &machine, index});
        }
      }

      std::stable_sort(declarations.begin(), declarations.end(), [](const Declaration& left, const Declaration& right) static {
        return left.location.line != right.location.line ? left.location.line < right.location.line : left.location.column < right.location.column;
      });

      return declarations;
    }

    std::string_view camelCaseKindName(DeclarationKind kind) {
      if (kind == DeclarationKind::Action) {
        return "action";
      }

      if (kind == DeclarationKind::Machine) {
        return "machine";
      }

      return "state";
    }

    void validateName(const Schema& schema, const Declaration& declaration) {
      const bool isType = declaration.type != nullptr;

      if (isType && !isPascalCase(*declaration.name)) {
        throw SchemaError(schema.fileName, declaration.location, "invalid type name \"" + *declaration.name + "\": use PascalCase ([A-Z][A-Za-z0-9]*)");
      }

      if (isType && *declaration.name == "Plugin") {
        throw SchemaError(schema.fileName, declaration.location, "\"Plugin\" is reserved: a namespace holds its plugin's class");
      }

      if (!isType && !isCamelCase(*declaration.name)) {
        throw SchemaError(schema.fileName, declaration.location, camelCaseMessage(camelCaseKindName(declaration.kind), *declaration.name) + ": use camelCase ([a-z][A-Za-z0-9]*) and avoid C++ reserved words");
      }
    }

    void validateMachine(const Schema& schema, const Declaration& declaration) {
      if (declaration.machine->states.empty()) {
        throw SchemaError(schema.fileName, declaration.location, "machine " + declaration.machine->name + " has no state: a machine needs at least one");
      }
    }

    std::string withArticle(TypeKind kind) {
      return std::string(kind == TypeKind::Event ? "an " : "a ") + std::string(typeKindName(kind));
    }

    void validateEnum(const Schema& schema, const Type& type) {
      if (type.values.empty()) {
        throw SchemaError(schema.fileName, type.location, "enum " + type.name + " has no value: an enum needs at least one");
      }

      std::set<std::string_view> seen;

      for (const EnumValue& value : type.values) {
        if (!isCamelCase(value.name)) {
          throw SchemaError(schema.fileName, value.location, camelCaseMessage("enum value", value.name) + " in " + type.name + ": use camelCase ([a-z][A-Za-z0-9]*) and avoid C++ reserved words");
        }

        if (!seen.insert(value.name).second) {
          throw SchemaError(schema.fileName, value.location, "repeated value \"" + value.name + "\" in enum " + type.name);
        }
      }
    }

    void validateFields(const Schema& schema, const Declaration& declaration) {
      const Type& type = *declaration.type;

      if (type.fields.empty() && declaration.kind == DeclarationKind::Component) {
        throw SchemaError(schema.fileName, declaration.location, "component " + type.name + " has no fields: use tag " + type.name);
      }

      const bool needsFields = declaration.kind != DeclarationKind::Component && declaration.kind != DeclarationKind::Tag;

      if (type.fields.empty() && needsFields) {
        throw SchemaError(schema.fileName, declaration.location, std::string(typeKindName(type.kind)) + " " + type.name + " has no fields: " + withArticle(type.kind) + " needs at least one field");
      }

      std::set<std::string_view> seen;

      for (const Field& field : type.fields) {
        if (!isCamelCase(field.name)) {
          throw SchemaError(schema.fileName, field.location, camelCaseMessage("field", field.name) + " in " + type.name + ": use camelCase ([a-z][A-Za-z0-9]*) and avoid C++ reserved words");
        }

        if (!seen.insert(field.name).second) {
          throw SchemaError(schema.fileName, field.location, "repeated field \"" + field.name + "\" in " + type.name);
        }
      }
    }

  }

  void validateSchema(const Schema& schema) {
    std::set<std::string> names;

    for (const Declaration& declaration : inSourceOrder(schema)) {
      validateName(schema, declaration);

      if (declaration.kind == DeclarationKind::Enum) {
        validateEnum(schema, *declaration.type);
      } else if (declaration.type != nullptr && declaration.kind != DeclarationKind::Asset) {
        validateFields(schema, declaration);
      }

      if (!names.insert(*declaration.name).second) {
        throw SchemaError(schema.fileName, declaration.location, "repeated name \"" + *declaration.name + "\"");
      }

      if (declaration.kind == DeclarationKind::Machine) {
        validateMachine(schema, declaration);

        // The scope tag type of the machine takes a name of the namespace.
        if (!names.insert(machineTypeName(*declaration.name)).second) {
          throw SchemaError(schema.fileName, declaration.location, "repeated name \"" + machineTypeName(*declaration.name) + "\"");
        }
      }

      if (declaration.kind == DeclarationKind::State && declaration.stateIndex >= MaxStatesPerMachine) {
        throw SchemaError(schema.fileName, declaration.location, "machine " + declaration.machine->name + " has " + std::to_string(declaration.machine->states.size()) + " states; the maximum is " + std::to_string(MaxStatesPerMachine));
      }
    }

    for (const Type& type : schema.enums) {
      for (const EnumValue& value : type.values) {
        if (names.count(value.name) != 0) {
          throw SchemaError(schema.fileName, value.location, "enum value \"" + value.name + "\" in " + type.name + " repeats a name of the file");
        }
      }
    }
  }

}
