#include "widgets.hpp"

#include <imgui.h>

#include <charconv>
#include <cstdint>

namespace oly::inspector_imgui::detail {
  namespace {
    constexpr float ValueWidth = 150.0f;
    constexpr size_t TextBufferBytes = 48;
    constexpr const char* SinglePrecisionFormat = "%.9g";
    constexpr const char* DoublePrecisionFormat = "%.17g";

    template <class Float>
    std::string formatFloat(Float value) {
      char buffer[TextBufferBytes];
      const std::to_chars_result result = std::to_chars(buffer, buffer + sizeof(buffer), value);

      return std::string(buffer, result.ptr);
    }

    template <class Scalar>
    std::string formatScalar(Scalar value) {
      if constexpr (std::is_floating_point_v<Scalar>) {
        return formatFloat(value);
      } else {
        return std::to_string(value);
      }
    }

    template <class Scalar>
    std::optional<std::string> editScalar(const inspector::FieldRow& row, const char* label, ImGuiDataType dataType, const char* format) {
      Scalar value{};
      std::from_chars(row.text.data(), row.text.data() + row.text.size(), value);

      ImGui::SetNextItemWidth(ValueWidth);

      if (!ImGui::InputScalar(label, dataType, &value, nullptr, nullptr, format, ImGuiInputTextFlags_EnterReturnsTrue)) {
        return std::nullopt;
      }

      return formatScalar(value);
    }

    std::optional<std::string> editWideInteger(const inspector::FieldRow& row, const char* label, TextEdit& edit) {
      const bool editing = edit.path == row.path;
      char buffer[TextBufferBytes];
      const std::string& source = editing ? edit.text : row.text;
      const size_t length = std::min(source.size(), sizeof(buffer) - 1);
      source.copy(buffer, length);
      buffer[length] = '\0';

      ImGui::SetNextItemWidth(ValueWidth);
      const bool committed = ImGui::InputText(label, buffer, sizeof(buffer), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CharsNoBlank);

      if (committed) {
        edit = {};

        return std::string(buffer);
      }

      if (ImGui::IsItemActive()) {
        edit = {row.path, buffer};
      } else if (editing) {
        edit = {};
      }

      return std::nullopt;
    }

    std::optional<std::string> editEnum(const inspector::FieldRow& row, const char* label) {
      std::optional<std::string> chosen;

      ImGui::SetNextItemWidth(ValueWidth);

      if (ImGui::BeginCombo(label, row.text.c_str())) {
        for (const std::string_view name : row.valueType->enumValues) {
          const std::string text(name);

          if (ImGui::Selectable(text.c_str(), text == row.text)) {
            chosen = text;
          }
        }

        ImGui::EndCombo();
      }

      return chosen;
    }
  }

  std::optional<std::string> valueWidget(const inspector::FieldRow& row, const char* label, TextEdit& edit) {
    using core::FieldType;

    switch (row.type) {
      case FieldType::F32:
        return editScalar<float>(row, label, ImGuiDataType_Float, SinglePrecisionFormat);
      case FieldType::F64:
        return editScalar<double>(row, label, ImGuiDataType_Double, DoublePrecisionFormat);
      case FieldType::I8:
        return editScalar<int8_t>(row, label, ImGuiDataType_S8, nullptr);
      case FieldType::U8:
        return editScalar<uint8_t>(row, label, ImGuiDataType_U8, nullptr);
      case FieldType::I16:
        return editScalar<int16_t>(row, label, ImGuiDataType_S16, nullptr);
      case FieldType::U16:
        return editScalar<uint16_t>(row, label, ImGuiDataType_U16, nullptr);
      case FieldType::I32:
        return editScalar<int32_t>(row, label, ImGuiDataType_S32, nullptr);
      case FieldType::U32:
        return editScalar<uint32_t>(row, label, ImGuiDataType_U32, nullptr);
      case FieldType::I64:
      case FieldType::U64:
        return editWideInteger(row, label, edit);
      case FieldType::Enum:
        return editEnum(row, label);
      case FieldType::Entity:
      case FieldType::Struct:
        ImGui::Text("%s: %s", label, row.text.c_str());

        return std::nullopt;
    }

    return std::nullopt;
  }
}
