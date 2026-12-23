#include "path.hpp"

#include <charconv>
#include <system_error>

#include "text.hpp"

namespace oly::inspector {

  namespace {

    const core::FieldDescriptor* findField(const core::TypeDescriptor& owner, std::string_view name) {
      for (const core::FieldDescriptor& field : owner.fields) {
        if (field.name == name) {
          return &field;
        }
      }

      return nullptr;
    }

  }

  std::optional<ResolvedField> resolve(std::span<const core::TypeDescriptor> table, const core::TypeDescriptor& type, std::string_view fieldPath) {
    const core::TypeDescriptor* owner = &type;
    const core::FieldDescriptor* field = nullptr;
    const core::TypeDescriptor* valueType = nullptr;
    uint32_t offset = 0;
    bool indexed = false;

    while (!fieldPath.empty()) {
      if (fieldPath.front() == '.') {
        fieldPath.remove_prefix(1);

        const std::string_view name = fieldPath.substr(0, fieldPath.find_first_of(".["));

        fieldPath.remove_prefix(name.size());

        if (field != nullptr) {
          const bool isOneStruct = field->type == core::FieldType::Struct && (field->arrayLength == 0 || indexed);

          if (!isOneStruct) {
            return std::nullopt;
          }

          owner = valueType;
        }

        const core::FieldDescriptor* next = findField(*owner, name);

        if (next == nullptr) {
          return std::nullopt;
        }

        field = next;
        valueType = field->typeId == core::NoStableId ? nullptr : core::findTypeDescriptor(table, field->typeId);
        offset += field->offset;
        indexed = false;

        if (!isInspectable(field->type, valueType)) {
          return std::nullopt;
        }
      } else if (fieldPath.front() == '[') {
        const size_t close = fieldPath.find(']');

        const bool indexesAnArray = close != std::string_view::npos && field != nullptr && field->arrayLength != 0 && !indexed;

        if (!indexesAnArray) {
          return std::nullopt;
        }

        const std::string_view digits = fieldPath.substr(1, close - 1);
        uint32_t index = 0;
        const auto result = std::from_chars(digits.data(), digits.data() + digits.size(), index);
        const bool isInRange = result.ec == std::errc{} && result.ptr == digits.data() + digits.size() && index < field->arrayLength;

        if (!isInRange) {
          return std::nullopt;
        }

        offset += index * elementSize(field->type, valueType);
        indexed = true;
        fieldPath.remove_prefix(close + 1);
      } else {
        return std::nullopt;
      }
    }

    const bool endsOnValue = field != nullptr && (field->arrayLength == 0 || indexed) && field->type != core::FieldType::Struct;

    if (!endsOnValue) {
      return std::nullopt;
    }

    return ResolvedField{offset, field->type, valueType};
  }

}
