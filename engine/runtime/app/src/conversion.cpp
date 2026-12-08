#include "conversion.hpp"

#include <cstring>

#include "oly/assets/handle.hpp"
#include "oly/ecs/entity.hpp"

namespace oly::app::detail {
  namespace {
    const SavedField* findSavedField(const SavedType& type, std::string_view name) {
      for (const SavedField& field : type.fields) {
        if (field.name == name) {
          return &field;
        }
      }

      return nullptr;
    }

    uint64_t readUnsigned(const std::byte* source, uint32_t size) {
      uint64_t value = 0;
      std::memcpy(&value, source, size);

      return value;
    }
  }

  size_t scalarSize(core::FieldType type) noexcept {
    switch (type) {
      case core::FieldType::I8:
      case core::FieldType::U8:
        return 1;
      case core::FieldType::I16:
      case core::FieldType::U16:
        return 2;
      case core::FieldType::F32:
      case core::FieldType::I32:
      case core::FieldType::U32:
        return 4;
      case core::FieldType::F64:
      case core::FieldType::I64:
      case core::FieldType::U64:
        return 8;
      case core::FieldType::Entity:
        return sizeof(ecs::Entity);
      case core::FieldType::Handle:
        return sizeof(assets::UntypedHandle);
      case core::FieldType::Struct:
      case core::FieldType::Enum:
        break;
    }

    return 0;
  }

  bool typesMatch(const SavedType& saved, const core::TypeDescriptor& local, const SaveReader& reader, std::span<const core::TypeDescriptor> table) {
    if (saved.kind != local.kind || saved.size != local.size || saved.alignment != local.alignment || saved.fields.size() != local.fields.size() || saved.enumValues.size() != local.enumValues.size()) {
      return false;
    }

    for (size_t index = 0; index < saved.enumValues.size(); ++index) {
      if (saved.enumValues[index] != local.enumValues[index]) {
        return false;
      }
    }

    for (size_t index = 0; index < saved.fields.size(); ++index) {
      const SavedField& savedField = saved.fields[index];
      const core::FieldDescriptor& localField = local.fields[index];

      if (savedField.name != localField.name || savedField.type != localField.type || savedField.offset != localField.offset || savedField.arrayLength != localField.arrayLength || savedField.typeId != localField.typeId) {
        return false;
      }

      if (savedField.typeId == core::NoStableId) {
        continue;
      }

      const SavedType* savedNested = reader.findType(savedField.typeId);
      const core::TypeDescriptor* localNested = core::findTypeDescriptor(table, savedField.typeId);

      if (savedNested == nullptr || localNested == nullptr || !typesMatch(*savedNested, *localNested, reader, table)) {
        return false;
      }
    }

    return true;
  }

  std::unique_ptr<TypeConversion> TypeConversion::plan(const SaveReader& reader, const SavedType& saved, const core::TypeDescriptor& local, std::span<const core::TypeDescriptor> table, const std::string& path, ConversionNotes& notes, std::string& refusal) {
    std::unique_ptr<TypeConversion> conversion(new TypeConversion());
    conversion->sourceSize_ = saved.size;
    conversion->destinationSize_ = local.size;

    for (const SavedField& savedField : saved.fields) {
      bool kept = false;

      for (const core::FieldDescriptor& localField : local.fields) {
        kept = kept || localField.name == savedField.name;
      }

      if (!kept) {
        notes.droppedFields.push_back(path + "." + savedField.name);
      }
    }

    for (const core::FieldDescriptor& localField : local.fields) {
      const std::string fieldPath = path + "." + std::string(localField.name);
      const SavedField* savedField = findSavedField(saved, localField.name);
      const uint32_t elements = localField.arrayLength == 0 ? 1 : localField.arrayLength;

      if (savedField == nullptr) {
        notes.zeroedFields.push_back(fieldPath);

        if (localField.type == core::FieldType::Entity) {
          Field field{};
          field.action = Field::Action::NullEntity;
          field.destinationOffset = localField.offset;
          field.elements = elements;
          field.elementSize = sizeof(ecs::Entity);
          conversion->fields_.push_back(std::move(field));
        }

        if (localField.type == core::FieldType::Struct) {
          const core::TypeDescriptor* nested = core::findTypeDescriptor(table, localField.typeId);

          for (uint32_t element = 0; nested != nullptr && element < elements; ++element) {
            conversion->planNullEntities(*nested, localField.offset + element * nested->size, table);
          }
        }

        continue;
      }

      if (savedField->type != localField.type || savedField->arrayLength != localField.arrayLength || savedField->typeId != localField.typeId) {
        refusal = "the field " + fieldPath + " changed its type, which a load does not convert";
        return nullptr;
      }

      Field field{};
      field.sourceOffset = savedField->offset;
      field.destinationOffset = localField.offset;
      field.elements = elements;

      if (localField.type == core::FieldType::Struct || localField.type == core::FieldType::Enum) {
        const SavedType* savedNested = reader.findType(localField.typeId);
        const core::TypeDescriptor* localNested = core::findTypeDescriptor(table, localField.typeId);

        if (savedNested == nullptr || localNested == nullptr) {
          refusal = "the field " + fieldPath + " names a type that this build or the save does not describe";
          return nullptr;
        }

        field.sourceElementSize = savedNested->size;
        field.destinationElementSize = localNested->size;

        if (localField.type == core::FieldType::Enum) {
          field.action = Field::Action::Enum;
          field.enumName = std::string(localNested->qualifiedName);

          for (const std::string& value : savedNested->enumValues) {
            uint32_t mapped = InvalidValue;

            for (size_t index = 0; index < localNested->enumValues.size(); ++index) {
              if (localNested->enumValues[index] == value) {
                mapped = static_cast<uint32_t>(index);
              }
            }

            field.enumMap.push_back(mapped);
          }
        } else {
          field.action = Field::Action::Struct;
          field.nested = plan(reader, *savedNested, *localNested, table, fieldPath, notes, refusal);

          if (field.nested == nullptr) {
            return nullptr;
          }
        }
      } else {
        field.action = Field::Action::Copy;
        field.elementSize = static_cast<uint32_t>(scalarSize(localField.type));
      }

      conversion->fields_.push_back(std::move(field));
    }

    return conversion;
  }

  void TypeConversion::planNullEntities(const core::TypeDescriptor& type, uint32_t baseOffset, std::span<const core::TypeDescriptor> table) {
    for (const core::FieldDescriptor& field : type.fields) {
      const uint32_t elements = field.arrayLength == 0 ? 1 : field.arrayLength;

      if (field.type == core::FieldType::Entity) {
        Field nullEntity{};
        nullEntity.action = Field::Action::NullEntity;
        nullEntity.destinationOffset = baseOffset + field.offset;
        nullEntity.elements = elements;
        nullEntity.elementSize = sizeof(ecs::Entity);
        fields_.push_back(std::move(nullEntity));
      } else if (field.type == core::FieldType::Struct) {
        const core::TypeDescriptor* nested = core::findTypeDescriptor(table, field.typeId);

        for (uint32_t element = 0; nested != nullptr && element < elements; ++element) {
          planNullEntities(*nested, baseOffset + field.offset + element * nested->size, table);
        }
      }
    }
  }

  bool TypeConversion::convert(const std::byte* source, size_t rows, std::byte* destination, std::string& error) const {
    for (size_t row = 0; row < rows; ++row) {
      if (!convertValue(source + row * sourceSize_, destination + row * destinationSize_, error)) {
        return false;
      }
    }

    return true;
  }

  bool TypeConversion::convertValue(const std::byte* source, std::byte* destination, std::string& error) const {
    for (const Field& field : fields_) {
      switch (field.action) {
        case Field::Action::Copy:
          std::memcpy(destination + field.destinationOffset, source + field.sourceOffset, static_cast<size_t>(field.elementSize) * field.elements);
          break;
        case Field::Action::NullEntity:
          for (uint32_t element = 0; element < field.elements; ++element) {
            std::memcpy(destination + field.destinationOffset + static_cast<size_t>(element) * field.elementSize, &ecs::NullEntity, sizeof(ecs::Entity));
          }

          break;
        case Field::Action::Struct:
          for (uint32_t element = 0; element < field.elements; ++element) {
            const bool converted = field.nested->convertValue(source + field.sourceOffset + static_cast<size_t>(element) * field.sourceElementSize, destination + field.destinationOffset + static_cast<size_t>(element) * field.destinationElementSize, error);

            if (!converted) {
              return false;
            }
          }

          break;
        case Field::Action::Enum:
          for (uint32_t element = 0; element < field.elements; ++element) {
            const uint64_t saved = readUnsigned(source + field.sourceOffset + static_cast<size_t>(element) * field.sourceElementSize, field.sourceElementSize);

            if (saved >= field.enumMap.size() || field.enumMap[saved] == InvalidValue) {
              error = "a saved value " + std::to_string(saved) + " of " + field.enumName + " has no name in this build";
              return false;
            }

            const uint64_t mapped = field.enumMap[saved];
            std::memcpy(destination + field.destinationOffset + static_cast<size_t>(element) * field.destinationElementSize, &mapped, field.destinationElementSize);
          }

          break;
      }
    }

    return true;
  }
}
