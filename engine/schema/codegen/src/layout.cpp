#include "oly/schema/layout.hpp"

#include <algorithm>

namespace oly::schema {

  namespace {

    struct Measure {
      uint64_t size = 0;
      uint32_t alignment = 1;
    };

    uint64_t alignUp(uint64_t value, uint32_t alignment) {
      return (value + alignment - 1) / alignment * alignment;
    }

    const Type* findTypeOf(const Field& field, const Schema& own, std::span<const Schema* const> visible) {
      const Type* inOwn = findDataType(own, field.typeName);

      if (inOwn != nullptr && inOwn->namespaceName == field.typeNamespace) {
        return inOwn;
      }

      for (const Schema* schema : visible) {
        const Type* found = findDataType(*schema, field.typeName);

        if (found != nullptr && found->namespaceName == field.typeNamespace) {
          return found;
        }
      }

      return nullptr;
    }

    Measure measureOf(const Field& field, const Schema& own, std::span<const Schema* const> visible) {
      Measure element{scalarSize(field.scalar), scalarAlignment(field.scalar)};

      if (field.kind == FieldKind::Handle) {
        element = {HandleSize, HandleAlignment};
      } else if (field.kind != FieldKind::Scalar) {
        const Type& type = *findTypeOf(field, own, visible);

        element = {type.layout.size, type.layout.alignment};
      }

      return {element.size * std::max<uint32_t>(field.arrayLength, 1), element.alignment};
    }

  }

  uint32_t scalarSize(ScalarType type) {
    switch (type) {
      case ScalarType::I8:
      case ScalarType::U8:
        return 1;
      case ScalarType::I16:
      case ScalarType::U16:
        return 2;
      case ScalarType::F32:
      case ScalarType::I32:
      case ScalarType::U32:
        return 4;
      case ScalarType::F64:
      case ScalarType::I64:
      case ScalarType::U64:
      case ScalarType::Entity:
        return 8;
    }

    return 0;
  }

  uint32_t scalarAlignment(ScalarType type) {
    return type == ScalarType::Entity ? 4 : scalarSize(type);
  }

  std::optional<Layout> computeLayout(std::vector<Field>& fields, const Schema& own, std::span<const Schema* const> visible) {
    Layout layout;
    uint64_t offset = 0;

    for (Field& field : fields) {
      const Measure measure = measureOf(field, own, visible);

      offset = alignUp(offset, measure.alignment);

      if (offset > MaxTypeSize) {
        return std::nullopt;
      }

      field.offset = static_cast<uint32_t>(offset);
      offset += measure.size;
      layout.alignment = std::max(layout.alignment, measure.alignment);
    }

    const uint64_t size = alignUp(offset, layout.alignment);

    if (size > MaxTypeSize) {
      return std::nullopt;
    }

    layout.size = static_cast<uint32_t>(size);

    return layout;
  }

  bool hasPadding(const std::vector<Field>& fields, const Layout& layout, const Schema& own, std::span<const Schema* const> visible) {
    uint64_t filled = 0;

    for (const Field& field : fields) {
      filled += measureOf(field, own, visible).size;

      if (field.kind == FieldKind::Struct && findTypeOf(field, own, visible)->hasPadding) {
        return true;
      }
    }

    return filled < layout.size;
  }

}
