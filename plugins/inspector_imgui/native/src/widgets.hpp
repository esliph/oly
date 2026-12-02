#pragma once

#include <optional>
#include <string>

#include "oly/inspector/plugin.hpp"

namespace oly::inspector_imgui::detail {
  // The text of a 64-bit field while the person types it: Enter commits, so it must outlive the frames in between.
  struct TextEdit {
    std::string path;
    std::string text;
  };

  // Draws the widget of a Value row and returns the text to write when the person committed a value in this frame.
  std::optional<std::string> valueWidget(const inspector::FieldRow& row, const char* label, TextEdit& edit);
}
