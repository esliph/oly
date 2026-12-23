#include "text.hpp"

#include <charconv>
#include <cmath>
#include <cstring>
#include <limits>
#include <system_error>
#include <type_traits>

#include "oly/assets/handle.hpp"
#include "oly/assets/server.hpp"
#include "oly/assets/source.hpp"
#include "oly/ecs/entity.hpp"

namespace oly::inspector {

  namespace {

    constexpr size_t TextCapacity = 64;

    template <class Integer>
    using Wide = std::conditional_t<std::is_signed_v<Integer>, int64_t, uint64_t>;

    template <class Integer>
    std::string integerText(const std::byte* field) {
      Integer value{};
      std::memcpy(&value, field, sizeof(Integer));

      char buffer[TextCapacity];
      const auto result = std::to_chars(buffer, buffer + TextCapacity, static_cast<Wide<Integer>>(value));

      return std::string(buffer, result.ptr);
    }

    template <class Floating>
    std::string floatingText(const std::byte* field) {
      Floating value{};
      std::memcpy(&value, field, sizeof(Floating));

      char buffer[TextCapacity];
      const auto result = std::to_chars(buffer, buffer + TextCapacity, value);

      return std::string(buffer, result.ptr);
    }

    std::string entityText(const std::byte* field) {
      ecs::Entity entity{};
      std::memcpy(&entity, field, sizeof(ecs::Entity));

      if (entity == ecs::NullEntity) {
        return "null";
      }

      return std::to_string(entity.index) + ":" + std::to_string(entity.generation);
    }

    std::string_view stateName(assets::LoadState state) {
      switch (state) {
        case assets::LoadState::NotLoaded:
          return "NotLoaded";
        case assets::LoadState::Loading:
          return "Loading";
        case assets::LoadState::Loaded:
          return "Loaded";
        case assets::LoadState::Failed:
          return "Failed";
      }

      return {};
    }

    std::string handleText(const std::byte* field, const assets::AssetServer& assets) {
      assets::UntypedHandle handle{};
      std::memcpy(&handle, field, sizeof(assets::UntypedHandle));

      if (handle.isNull()) {
        return "null";
      }

      // Every live asset has a path: an empty one means the handle's slot was freed or reused.
      const std::string_view path = assets.path(handle);

      if (path.empty()) {
        return "stale";
      }

      const std::string_view state = stateName(assets.state(handle));

      return std::string(path) + " (" + std::string(state) + ")";
    }

    std::string enumText(const std::byte* field, const core::TypeDescriptor& descriptor) {
      uint64_t value = 0;
      std::memcpy(&value, field, descriptor.size);

      if (value < descriptor.enumValues.size()) {
        return std::string(descriptor.enumValues[value]);
      }

      return std::to_string(value);
    }

    template <class Integer>
    WriteError parseInteger(std::string_view text, std::span<std::byte> out) {
      Wide<Integer> value{};
      const auto result = std::from_chars(text.data(), text.data() + text.size(), value);

      const bool isNumber = result.ec == std::errc{} && result.ptr == text.data() + text.size();
      const bool isInRange = value >= static_cast<Wide<Integer>>(std::numeric_limits<Integer>::lowest()) && value <= static_cast<Wide<Integer>>(std::numeric_limits<Integer>::max());

      if (!isNumber || !isInRange) {
        return WriteError::DoesNotFit;
      }

      const Integer narrowed = static_cast<Integer>(value);

      std::memcpy(out.data(), &narrowed, sizeof(Integer));

      return WriteError::None;
    }

    template <class Floating>
    WriteError parseFloating(std::string_view text, std::span<std::byte> out) {
      Floating value{};
      const auto result = std::from_chars(text.data(), text.data() + text.size(), value);

      const bool isFiniteNumber = result.ec == std::errc{} && result.ptr == text.data() + text.size() && std::isfinite(value);

      if (!isFiniteNumber) {
        return WriteError::DoesNotFit;
      }

      std::memcpy(out.data(), &value, sizeof(Floating));

      return WriteError::None;
    }

    WriteError parseEnum(std::string_view text, const core::TypeDescriptor& descriptor, std::span<std::byte> out) {
      for (uint64_t value = 0; value < descriptor.enumValues.size(); ++value) {
        if (descriptor.enumValues[value] == text) {
          std::memcpy(out.data(), &value, descriptor.size);
          return WriteError::None;
        }
      }

      return WriteError::UnknownEnumValue;
    }

  }

  bool isInspectable(core::FieldType type, const core::TypeDescriptor* valueType) {
    if (type != core::FieldType::Struct && type != core::FieldType::Enum) {
      return true;
    }

    if (valueType == nullptr) {
      return false;
    }

    const uint32_t size = valueType->size;
    const bool isIntegerSize = size == 1 || size == 2 || size == 4 || size == 8;

    return type == core::FieldType::Struct || isIntegerSize;
  }

  uint32_t elementSize(core::FieldType type, const core::TypeDescriptor* valueType) {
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
        return static_cast<uint32_t>(sizeof(ecs::Entity));
      case core::FieldType::Handle:
        return static_cast<uint32_t>(sizeof(assets::UntypedHandle));
      case core::FieldType::Struct:
      case core::FieldType::Enum:
        return valueType->size;
    }

    return 0;
  }

  std::string formatValue(const std::byte* field, core::FieldType type, const core::TypeDescriptor* valueType, const assets::AssetServer& assets) {
    switch (type) {
      case core::FieldType::F32:
        return floatingText<float>(field);
      case core::FieldType::F64:
        return floatingText<double>(field);
      case core::FieldType::I8:
        return integerText<int8_t>(field);
      case core::FieldType::U8:
        return integerText<uint8_t>(field);
      case core::FieldType::I16:
        return integerText<int16_t>(field);
      case core::FieldType::U16:
        return integerText<uint16_t>(field);
      case core::FieldType::I32:
        return integerText<int32_t>(field);
      case core::FieldType::U32:
        return integerText<uint32_t>(field);
      case core::FieldType::I64:
        return integerText<int64_t>(field);
      case core::FieldType::U64:
        return integerText<uint64_t>(field);
      case core::FieldType::Entity:
        return entityText(field);
      case core::FieldType::Enum:
        return enumText(field, *valueType);
      case core::FieldType::Handle:
        return handleText(field, assets);
      case core::FieldType::Struct:
        return {};
    }

    return {};
  }

  WriteError parseValue(std::string_view text, core::FieldType type, const core::TypeDescriptor* valueType, std::span<std::byte> out) {
    switch (type) {
      case core::FieldType::F32:
        return parseFloating<float>(text, out);
      case core::FieldType::F64:
        return parseFloating<double>(text, out);
      case core::FieldType::I8:
        return parseInteger<int8_t>(text, out);
      case core::FieldType::U8:
        return parseInteger<uint8_t>(text, out);
      case core::FieldType::I16:
        return parseInteger<int16_t>(text, out);
      case core::FieldType::U16:
        return parseInteger<uint16_t>(text, out);
      case core::FieldType::I32:
        return parseInteger<int32_t>(text, out);
      case core::FieldType::U32:
        return parseInteger<uint32_t>(text, out);
      case core::FieldType::I64:
        return parseInteger<int64_t>(text, out);
      case core::FieldType::U64:
        return parseInteger<uint64_t>(text, out);
      case core::FieldType::Entity:
        return WriteError::EntityFieldIsReadOnly;
      case core::FieldType::Enum:
        return parseEnum(text, *valueType, out);
      case core::FieldType::Struct:
      case core::FieldType::Handle:
        return WriteError::UnknownPath;
    }

    return WriteError::UnknownPath;
  }

}
