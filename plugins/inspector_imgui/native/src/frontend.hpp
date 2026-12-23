#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/ecs/entity.hpp"
#include "oly/inspector/plugin.hpp"
#include "oly/native_host/window.hpp"
#include "oly/profiler/plugin.hpp"
#include "oly/render2d/device.hpp"
#include "profiler_panel.hpp"
#include "widgets.hpp"

struct ImGuiContext;

namespace oly::inspector_imgui::detail {

  // The ImGui context, its two backends and the state of the panel. Its destructor shuts the backends down, so the
  // device must still exist when it runs.
  class Frontend {
   private:
    struct Rectangle {
      float left;
      float top;
      float right;
      float bottom;
    };

    struct Failure {
      std::string path;
      inspector::WriteError error;
    };

    app::Engine& engine_;
    native_host::Window& window_;
    render2d::Device& device_;
    inspector::Plugin& inspector_;
    ProfilerPanel profilerPanel_;
    ImGuiContext* context_;
    native_host::EventFilterId filter_;
    Rectangle panel_{0.0f, 0.0f, 0.0f, 0.0f};
    bool collapsed_ = false;
    bool popupOpen_ = false;
    bool dragging_ = false;
    bool stale_ = true;
    double lastRebuild_ = 0.0;
    inspector::Listing listing_;
    std::vector<ecs::Entity> page_;
    std::vector<inspector::FieldRow> componentRows_;
    std::vector<inspector::FieldRow> resourceRows_;
    int selectedArchetype_ = -1;
    uint32_t pageFirst_ = 0;
    ecs::Entity selected_ = ecs::NullEntity;
    char entityField_[32] = {};
    TextEdit edit_;
    Failure failure_{{}, inspector::WriteError::None};

   public:
    Frontend(app::Engine& engine, native_host::Window& window, render2d::Device& device, inspector::Plugin& inspector, profiler::Plugin& profiler);
    ~Frontend();
    Frontend(const Frontend&) = delete;
    Frontend& operator=(const Frontend&) = delete;

    // A press or a motion over a panel (or while a popup or a drag holds), the wheel over the Profiler window, and a key
    // press while a field has the keyboard. A release is offered here too, but Window never withholds one.
    bool consume(const SDL_Event& event);
    // Runs the frame of ImGui up to ImGui::Render, and the panel's reads and edits of the World.
    void build(const app::StepInfo& step);
    // Draws what build produced. Touches the device only.
    void submit();

   private:
    bool insidePanel(float x, float y) const;
    bool archetypeSelected() const;
    void rebuild();
    void drawPanel(const app::StepInfo& step);
    void drawControls();
    void drawArchetypes();
    void drawEntities();
    void drawRows(const std::vector<inspector::FieldRow>& rows, bool resource);
    void select(ecs::Entity entity);
  };

  // A frame resource of the Engine. The Plugin owns the Frontend, so it dies with the plugins, before the device; the first
  // buildPanel creates it in the Plugin's slot, when the device exists.
  struct FrontendHandle {
    std::unique_ptr<Frontend>* slot;
    app::Engine* engine;
    inspector::Plugin* inspector;
    profiler::Plugin* profiler;
  };

}
