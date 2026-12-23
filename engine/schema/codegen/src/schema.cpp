#include "oly/schema/schema.hpp"

namespace oly::schema {

  SchemaError::SchemaError(std::string_view fileName, SourceLocation location, std::string_view message)
    : std::runtime_error(std::string(fileName) + ":" + std::to_string(location.line) + ":" + std::to_string(location.column) + ": " + std::string(message)) {}

  std::string_view scalarTypeName(ScalarType type) {
    switch (type) {
      case ScalarType::F32:
        return "f32";
      case ScalarType::F64:
        return "f64";
      case ScalarType::I8:
        return "i8";
      case ScalarType::U8:
        return "u8";
      case ScalarType::I16:
        return "i16";
      case ScalarType::U16:
        return "u16";
      case ScalarType::I32:
        return "i32";
      case ScalarType::U32:
        return "u32";
      case ScalarType::I64:
        return "i64";
      case ScalarType::U64:
        return "u64";
      case ScalarType::Entity:
        return "entity";
    }

    return {};
  }

  std::string_view typeKindName(TypeKind kind) {
    switch (kind) {
      case TypeKind::Component:
        return "component";
      case TypeKind::Tag:
        return "tag";
      case TypeKind::Event:
        return "event";
      case TypeKind::Struct:
        return "struct";
      case TypeKind::Enum:
        return "enum";
      case TypeKind::Resource:
        return "resource";
      case TypeKind::Asset:
        return "asset";
    }

    return {};
  }

  const Type* findDataType(const Schema& schema, std::string_view name) {
    for (const std::vector<Type>* group : {&schema.structs, &schema.enums}) {
      for (const Type& type : *group) {
        if (type.name == name) {
          return &type;
        }
      }
    }

    return nullptr;
  }

  const Type* findAsset(const Schema& schema, std::string_view name) {
    for (const Type& type : schema.assets) {
      if (type.name == name) {
        return &type;
      }
    }

    return nullptr;
  }

  std::string machineTypeName(std::string_view machineName) {
    std::string typeName(machineName);
    const bool startsLowerCase = !typeName.empty() && typeName.front() >= 'a' && typeName.front() <= 'z';

    if (startsLowerCase) {
      typeName.front() = static_cast<char>(typeName.front() - 'a' + 'A');
    }

    return typeName;
  }

  std::string_view actionKindName(ActionKind kind) {
    switch (kind) {
      case ActionKind::Button:
        return "button";
      case ActionKind::Axis2d:
        return "axis2d";
      case ActionKind::Pointer:
        return "pointer";
    }

    return {};
  }

}
