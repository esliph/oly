#include "widgets.hpp"

#include <imgui.h>

#include <algorithm>

namespace oly::inspector_imgui::detail {

  namespace {

    constexpr float ValueWidth = 150.0f;
    constexpr size_t TextBufferBytes = 48;

    // InputScalar clamps what is typed to the type, so a refused write would never show; and it forbids committing on
    // Enter, which a value being typed needs.
    std::optional<std::string> editNumber(const inspector::FieldRow& row, const char* label, TextEdit& edit) {
      const bool editing = edit.path == row.path;
      const std::string& source = editing ? edit.text : row.text;

      char buffer[TextBufferBytes];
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
    switch (row.type) {
      case core::FieldType::Enum:
        return editEnum(row, label);
      case core::FieldType::Entity:
      case core::FieldType::Struct:
      case core::FieldType::Handle:
        ImGui::Text("%s: %s", label, row.text.c_str());
        return std::nullopt;
      default:
        return editNumber(row, label, edit);
    }
  }

}
