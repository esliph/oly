#include "profiler_panel.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>

namespace oly::inspector_imgui::detail {

  namespace {

    constexpr float PanelLeft = 430.0f;
    constexpr float PanelWidth = 360.0f;
    constexpr float PanelHeight = 260.0f;
    constexpr float StripHeight = 50.0f;
    constexpr float RowHeight = 18.0f;
    constexpr float BudgetMilliseconds = 16.6f;
    constexpr double NanosecondsPerMillisecond = 1.0e6;
    constexpr double WindowMargin = 0.1;
    constexpr double MinimumSpan = 1000.0;
    constexpr double ZoomStep = 0.15;
    constexpr uint32_t NeighbourFrames = 2;
    constexpr ImU32 StripColor = IM_COL32(110, 160, 220, 255);
    constexpr ImU32 SelectedColor = IM_COL32(250, 210, 90, 255);
    constexpr ImU32 BudgetColor = IM_COL32(230, 90, 90, 255);

    uint64_t frameNanoseconds(const profiler::FrameSample& sample) {
      const profiler::Interval& frame = sample.intervals[0];
      return frame.endNanoseconds - frame.startNanoseconds;
    }

    ImU32 colorOf(const profiler::Interval& interval) {
      switch (interval.kind) {
        case profiler::IntervalKind::Frame:
          return IM_COL32(255, 255, 255, 200);
        case profiler::IntervalKind::Step:
          return IM_COL32(70, 110, 160, 120);
        case profiler::IntervalKind::Extract:
          return IM_COL32(150, 110, 170, 120);
        case profiler::IntervalKind::Render:
          return IM_COL32(170, 130, 80, 120);
        case profiler::IntervalKind::Flush:
          return IM_COL32(200, 200, 200, 255);
        default:
          break;
      }

      const float hue = static_cast<float>(std::hash<std::string_view>{}(interval.name) % 360) / 360.0f;
      const float brightness = interval.kind == profiler::IntervalKind::Blocks ? 0.75f : 0.95f;
      float red;
      float green;
      float blue;

      ImGui::ColorConvertHSVtoRGB(hue, 0.55f, brightness, red, green, blue);

      return ImGui::ColorConvertFloat4ToU32(ImVec4(red, green, blue, 1.0f));
    }

    // Frames, steps and phases mark the frames row; the rest of a row holds the spans the threads ran.
    void rowBounds(const profiler::Interval& interval, float rowTop, float& top, float& bottom) {
      switch (interval.kind) {
        case profiler::IntervalKind::Frame:
          top = rowTop;
          bottom = rowTop + 3.0f;
          break;
        case profiler::IntervalKind::Step:
        case profiler::IntervalKind::Extract:
        case profiler::IntervalKind::Render:
          top = rowTop + 3.0f;
          bottom = rowTop + RowHeight - 1.0f;
          break;
        case profiler::IntervalKind::Blocks:
          top = rowTop + RowHeight * 0.5f;
          bottom = rowTop + RowHeight - 1.0f;
          break;
        case profiler::IntervalKind::Flush:
          top = rowTop + RowHeight - 4.0f;
          bottom = rowTop + RowHeight - 1.0f;
          break;
        default:
          top = rowTop + 1.0f;
          bottom = rowTop + RowHeight * 0.5f;
      }
    }

    const char* kindName(profiler::IntervalKind kind) {
      switch (kind) {
        case profiler::IntervalKind::Frame:
          return "frame";
        case profiler::IntervalKind::Step:
          return "step";
        case profiler::IntervalKind::Extract:
          return "extract";
        case profiler::IntervalKind::Render:
          return "render";
        case profiler::IntervalKind::System:
          return "system";
        case profiler::IntervalKind::Blocks:
          return "blocks";
        case profiler::IntervalKind::Flush:
          return "flush";
      }

      return "";
    }

  }

  ProfilerPanel::ProfilerPanel(profiler::Plugin& profiler)
    : profiler_(profiler) {}

  bool ProfilerPanel::contains(float x, float y) const {
    return x >= rectangle_.left && x < rectangle_.right && y >= rectangle_.top && y < rectangle_.bottom;
  }

  uint32_t ProfilerPanel::selectedIndex() const {
    const uint32_t count = profiler_.frameCount();

    if (!following_) {
      for (uint32_t index = 0; index < count; ++index) {
        if (profiler_.frame(index).number == selectedNumber_) {
          return index;
        }
      }
    }

    return count - 1;
  }

  void ProfilerPanel::draw() {
    ImGui::SetNextWindowPos(ImVec2(PanelLeft, 0.0f), ImGuiCond_Once);
    ImGui::SetNextWindowSize(ImVec2(PanelWidth, PanelHeight), ImGuiCond_Once);

    const bool collapsed = !ImGui::Begin("Profiler");

    const ImVec2 position = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();

    // ImGui takes a press this far outside the window as a grab of its resize border.
    const ImGuiStyle& style = ImGui::GetStyle();
    const float border = std::max({style.TouchExtraPadding.x, style.TouchExtraPadding.y, style.WindowBorderHoverPadding});

    rectangle_ = {position.x - border, position.y - border, position.x + size.x + border, position.y + size.y + border};

    if (!collapsed) {
      drawControls();

      if (profiler_.frameCount() > 0) {
        drawStrip();
        drawTimeline(selectedIndex());
      }
    }

    ImGui::End();
  }

  void ProfilerPanel::drawControls() {
    if (ImGui::Button(profiler_.frozen() ? "Resume###freeze" : "Freeze###freeze")) {
      profiler_.setFrozen(!profiler_.frozen());
      following_ = following_ || !profiler_.frozen();
    }

    ImGui::SameLine();

    if (ImGui::Button("Write trace###writeTrace")) {
      writeTrace();
    }

    if (!traceMessage_.empty()) {
      ImGui::TextUnformatted(traceMessage_.c_str());
    }
  }

  void ProfilerPanel::writeTrace() {
    if (profiler_.frameCount() == 0) {
      traceMessage_ = "no frame to write yet";
      return;
    }

    const char* base = SDL_GetBasePath();
    const std::filesystem::path directory = base == nullptr ? "" : base;
    const uint64_t newestFrame = profiler_.frame(profiler_.frameCount() - 1).number;
    const std::filesystem::path path = directory / ("trace-" + std::to_string(newestFrame) + ".json");

    traceMessage_ = profiler_.writeTrace(path) ? path.string() : "cannot write " + path.string();
  }

  void ProfilerPanel::drawStrip() {
    const uint32_t count = profiler_.frameCount();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float width = std::max(ImGui::GetContentRegionAvail().x, 1.0f);
    const float barWidth = width / static_cast<float>(count);

    uint64_t longest = 0;

    for (uint32_t index = 0; index < count; ++index) {
      longest = std::max(longest, frameNanoseconds(profiler_.frame(index)));
    }

    const float scale = StripHeight / std::max(static_cast<float>(longest) / static_cast<float>(NanosecondsPerMillisecond), BudgetMilliseconds * 1.2f);

    ImGui::InvisibleButton("strip", ImVec2(width, StripHeight));

    if (ImGui::IsItemClicked()) {
      const float clickedBar = std::max(0.0f, (ImGui::GetIO().MousePos.x - origin.x) / barWidth);
      const uint32_t index = std::min(count - 1, static_cast<uint32_t>(clickedBar));

      selectedNumber_ = profiler_.frame(index).number;
      following_ = false;
    }

    const uint32_t selected = selectedIndex();
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    for (uint32_t index = 0; index < count; ++index) {
      const float height = static_cast<float>(frameNanoseconds(profiler_.frame(index))) / static_cast<float>(NanosecondsPerMillisecond) * scale;
      const float left = origin.x + barWidth * static_cast<float>(index);
      const float right = left + std::max(barWidth - 1.0f, 1.0f);
      const ImU32 color = index == selected ? SelectedColor : StripColor;

      drawList->AddRectFilled(ImVec2(left, origin.y + StripHeight - height), ImVec2(right, origin.y + StripHeight), color);
    }

    const float budget = origin.y + StripHeight - BudgetMilliseconds * scale;

    drawList->AddLine(ImVec2(origin.x, budget), ImVec2(origin.x + width, budget), BudgetColor);
  }

  void ProfilerPanel::drawTimeline(uint32_t selected) {
    const profiler::FrameSample sample = profiler_.frame(selected);

    // A new selection shows its whole frame; zooming and panning last until the selection changes.
    if (viewedNumber_ != sample.number) {
      viewStart_ = static_cast<double>(sample.intervals[0].startNanoseconds);
      viewSpan_ = std::max(static_cast<double>(frameNanoseconds(sample)) * (1.0 + WindowMargin), MinimumSpan);
    }

    viewedNumber_ = sample.number;

    const uint32_t first = selected >= NeighbourFrames ? selected - NeighbourFrames : 0;
    const uint32_t last = std::min(profiler_.frameCount() - 1, selected + NeighbourFrames);
    bool simulationRow = false;

    for (uint32_t index = first; index <= last; ++index) {
      for (const profiler::Interval& interval : profiler_.frame(index).intervals) {
        simulationRow = simulationRow || interval.lane == profiler::SimulationLane;
      }
    }

    const uint32_t laneCount = profiler_.laneCount();

    const auto rowOf = [&](uint32_t lane) {
      return lane > profiler::SimulationLane && !simulationRow ? lane - 1 : lane;
    };

    const uint32_t rowCount = simulationRow ? laneCount : laneCount - 1;
    const float height = RowHeight * static_cast<float>(rowCount);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float width = std::max(ImGui::GetContentRegionAvail().x, 1.0f);

    ImGui::InvisibleButton("timeline", ImVec2(width, height), ImGuiButtonFlags_MouseButtonLeft);

    const ImGuiIO& io = ImGui::GetIO();

    if (ImGui::IsItemHovered() && io.MouseWheel != 0.0f) {
      const double cursor = (io.MousePos.x - origin.x) / width;
      const double anchor = viewStart_ + cursor * viewSpan_;

      viewSpan_ = std::max(viewSpan_ * std::pow(1.0 - ZoomStep, io.MouseWheel), MinimumSpan);
      viewStart_ = anchor - cursor * viewSpan_;
    }

    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
      viewStart_ -= static_cast<double>(io.MouseDelta.x) / width * viewSpan_;
    }

    const double viewEnd = viewStart_ + viewSpan_;
    const double nanosecondsPerPixel = viewSpan_ / width;
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    drawList->PushClipRect(origin, ImVec2(origin.x + width, origin.y + height), true);

    for (uint32_t lane = 0; lane < laneCount; ++lane) {
      if (lane == profiler::SimulationLane && !simulationRow) {
        continue;
      }

      const float top = origin.y + RowHeight * static_cast<float>(rowOf(lane));

      drawList->AddText(ImVec2(origin.x + 2.0f, top + 2.0f), IM_COL32(255, 255, 255, 90), profiler_.laneName(lane).c_str());
      drawList->AddLine(ImVec2(origin.x, top + RowHeight), ImVec2(origin.x + width, top + RowHeight), IM_COL32(255, 255, 255, 30));
    }

    const profiler::Interval* hovered = nullptr;

    for (uint32_t index = first; index <= last; ++index) {
      for (const profiler::Interval& interval : profiler_.frame(index).intervals) {
        if (static_cast<double>(interval.endNanoseconds) < viewStart_ || static_cast<double>(interval.startNanoseconds) > viewEnd) {
          continue;
        }

        const float rowTop = origin.y + RowHeight * static_cast<float>(rowOf(interval.lane));
        float top;
        float bottom;

        rowBounds(interval, rowTop, top, bottom);

        const float left = origin.x + static_cast<float>((static_cast<double>(interval.startNanoseconds) - viewStart_) / nanosecondsPerPixel);
        const float right = std::max(origin.x + static_cast<float>((static_cast<double>(interval.endNanoseconds) - viewStart_) / nanosecondsPerPixel), left + 1.0f);

        drawList->AddRectFilled(ImVec2(left, top), ImVec2(right, bottom), colorOf(interval));

        const bool isUnderCursor = ImGui::IsItemHovered() && io.MousePos.x >= left && io.MousePos.x <= right && io.MousePos.y >= top && io.MousePos.y <= bottom;

        if (isUnderCursor) {
          hovered = &interval;
        }
      }
    }

    drawList->PopClipRect();

    if (hovered != nullptr && ImGui::BeginTooltip()) {
      const double milliseconds = static_cast<double>(hovered->endNanoseconds - hovered->startNanoseconds) / NanosecondsPerMillisecond;

      ImGui::Text("%.*s (%s)", static_cast<int>(hovered->name.size()), hovered->name.data(), kindName(hovered->kind));

      if (!hovered->phaseName.empty()) {
        ImGui::Text("phase %.*s", static_cast<int>(hovered->phaseName.size()), hovered->phaseName.data());
      }

      ImGui::Text("%.3f ms", milliseconds);

      if (hovered->blocks > 0) {
        ImGui::Text("blocks %u", hovered->blocks);
      }

      ImGui::EndTooltip();
    }
  }

}
