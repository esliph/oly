#include "resolution.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "oly/schema/layout.hpp"

namespace oly::schema {
  namespace {
    class Resolver {
     private:
      Schema& schema_;
      std::string_view namespaceName_;
      std::span<const Schema* const> visible_;

     public:
      Resolver(Schema& schema, std::string_view namespaceName, std::span<const Schema* const> visible)
        : schema_(schema),
          namespaceName_(namespaceName),
          visible_(visible) {}

      void resolve() {
        for (Type* type : inSourceOrder()) {
          resolveType(*type);
        }
      }

     private:
      [[noreturn]] void fail(SourceLocation location, const std::string& message) const {
        throw SchemaError(schema_.fileName, location, message);
      }

      std::vector<Type*> inSourceOrder() {
        std::vector<Type*> types;

        for (std::vector<Type>* group : {&schema_.types, &schema_.events, &schema_.structs, &schema_.enums, &schema_.resources}) {
          for (Type& type : *group) {
            types.push_back(&type);
          }
        }

        std::sort(types.begin(), types.end(), [](const Type* left, const Type* right) {
          return left->location.line != right->location.line ? left->location.line < right->location.line : left->location.column < right->location.column;
        });

        return types;
      }

      const Type* findDeclared(std::string_view name) const {
        for (const std::vector<Type>* group : {&schema_.types, &schema_.events, &schema_.structs, &schema_.enums, &schema_.resources}) {
          for (const Type& type : *group) {
            if (type.name == name) {
              return &type;
            }
          }
        }

        return nullptr;
      }

      const Schema* findVisible(std::string_view namespaceName) const {
        for (const Schema* schema : visible_) {
          if (schema->namespaceName == namespaceName) {
            return schema;
          }
        }

        return nullptr;
      }

      void resolveType(Type& type) {
        if (type.kind == TypeKind::Enum) {
          resolveEnum(type);
        } else {
          resolveFields(type);
        }

        type.namespaceName = std::string(namespaceName_);
        type.stableId = core::stableIdOf(qualifiedName(namespaceName_, type.name));
      }

      void resolveEnum(Type& type) const {
        type.storage = type.values.size() <= 0x100 ? ScalarType::U8 : (type.values.size() <= 0x10000 ? ScalarType::U16 : ScalarType::U32);
        type.layout = {scalarSize(type.storage), scalarAlignment(type.storage)};
      }

      void resolveFields(Type& type) {
        for (Field& field : type.fields) {
          if (!field.typeName.empty()) {
            resolveReference(type, field);
          }
        }

        const std::optional<Layout> layout = computeLayout(type.fields, schema_, visible_);

        if (!layout) {
          fail(type.location, std::string(typeKindName(type.kind)) + " " + type.name + " is larger than " + std::to_string(MaxTypeSize) + " bytes");
        }

        type.layout = *layout;
        type.hasPadding = hasPadding(type.fields, type.layout, schema_, visible_);
      }

      void resolveReference(const Type& owner, Field& field) const {
        const Type* found = field.typeNamespace.empty() || field.typeNamespace == namespaceName_ ? findOwn(owner, field) : findForeign(owner, field);

        field.kind = found->kind == TypeKind::Enum ? FieldKind::Enum : FieldKind::Struct;
        field.typeNamespace = found->namespaceName;

        if (found->kind == TypeKind::Enum) {
          field.scalar = found->storage;
        }
      }

      const Type* findForeign(const Type& owner, const Field& field) const {
        const Schema* schema = findVisible(field.typeNamespace);

        if (schema == nullptr) {
          fail(field.typeLocation, "field " + field.name + " in " + owner.name + " names namespace " + field.typeNamespace + ", which this file cannot see");
        }

        const Type* found = findDataType(*schema, field.typeName);

        if (found == nullptr) {
          fail(field.typeLocation, field.typeNamespace + " has no struct or enum " + field.typeName);
        }

        return found;
      }

      const Type* findOwn(const Type& owner, const Field& field) const {
        const Type* complete = findDataType(schema_, field.typeName);

        if (complete != nullptr && !complete->namespaceName.empty()) {
          return complete;
        }

        const Type* declared = findDeclared(field.typeName);

        if (declared == nullptr) {
          fail(field.typeLocation, "unknown type \"" + field.typeName + "\" for field " + field.name + " in " + owner.name + "; use a scalar (f32, f64, i8, u8, i16, u16, i32, u32, i64, u64, entity), or a struct or enum declared above");
        }

        if (declared == &owner) {
          fail(field.typeLocation, std::string(typeKindName(owner.kind)) + " " + owner.name + " cannot contain itself");
        }

        if (declared->kind != TypeKind::Struct && declared->kind != TypeKind::Enum) {
          fail(field.typeLocation, field.typeName + " is a " + std::string(typeKindName(declared->kind)) + "; a field takes a scalar, a struct or an enum");
        }

        fail(field.typeLocation, field.typeName + " is declared after field " + field.name + " in " + owner.name + ": declare it first");
      }
    };
  }

  void resolveSchema(Schema& schema, std::string_view namespaceName, std::span<const Schema* const> visible) {
    Resolver(schema, namespaceName, visible).resolve();
  }
}
