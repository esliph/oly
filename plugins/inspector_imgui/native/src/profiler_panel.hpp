#pragma once

#include <cstdint>
#include <string>

#include "oly/profiler/plugin.hpp"

namespace oly::inspector_imgui::detail {

  // The Profiler window: a strip of the kept frames and the timeline of the selected one. It reads the profiler's ring only.
  class ProfilerPanel {
   private:
    struct Rectangle {
      float left;
      float top;
      float right;
      float bottom;
    };

    profiler::Plugin& profiler_;
    Rectangle rectangle_{0.0f, 0.0f, 0.0f, 0.0f};
    bool following_ = true;
    uint64_t selectedNumber_ = 0;
    uint64_t viewedNumber_ = 0;
    double viewStart_ = 0.0;
    double viewSpan_ = 0.0;
    std::string traceMessage_;

   public:
    explicit ProfilerPanel(profiler::Plugin& profiler);

    // Inside the ImGui frame that Frontend::build runs.
    void draw();
    bool contains(float x, float y) const;

   private:
    uint32_t selectedIndex() const;
    void drawControls();
    void drawStrip();
    void drawTimeline(uint32_t selected);
    void writeTrace();
  };

}
