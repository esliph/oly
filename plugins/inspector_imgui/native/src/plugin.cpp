#include "oly/inspector_imgui/plugin.hpp"

#include "frontend.hpp"
#include "oly/app/engine.hpp"
#include "oly/inspector/plugin.hpp"
#include "oly/native_host/window.hpp"
#include "oly/profiler/plugin.hpp"
#include "oly/render2d/device.hpp"
#include "oly/render2d/plugin.hpp"

namespace oly::inspector_imgui {

  namespace {

    // Reads and edits the World, so it runs alone in its phase: the panel is built where no simulation step runs.
    void buildPanel(app::FrameRes<const detail::FrontendHandle> handle, app::FrameRes<native_host::Window> window, app::FrameRes<render2d::Device> device, const app::StepInfo& step, ecs::World&) {
      std::unique_ptr<detail::Frontend>& frontend = *handle->slot;

      if (frontend == nullptr) {
        frontend = std::make_unique<detail::Frontend>(*handle->engine, *window, *device, *handle->inspector, *handle->profiler);
      }

      frontend->build(step);
    }

    // The device parameter orders this draw against the other systems that draw on it.
    void drawOverlay(app::FrameRes<const detail::FrontendHandle> handle, app::FrameRes<render2d::Device>) {
      if (*handle->slot != nullptr) {
        (*handle->slot)->submit();
      }
    }

  }

  Plugin::Plugin() = default;

  Plugin::~Plugin() = default;

  void Plugin::install(app::Engine& engine) {
    if (engine.tryFrameResource<native_host::Window>() == nullptr) {
      return;
    }

    profiler::Plugin& profiler = engine.plugin<profiler::Plugin>();

    if (!profiler.started()) {
      profiler.start();
    }

    engine.insertFrameResource(detail::FrontendHandle{&frontend_, &engine, &engine.plugin<inspector::Plugin>(), &profiler});

    engine.addPhase<Panel>(app::Extraction{}).after<render2d::CollectAtlases>();
    engine.addPhase<Overlay>(app::Frame{}).after<app::Render>();
    engine.addSystem<&buildPanel>(Panel{}, "inspector_imgui.buildPanel");
    engine.addSystem<&drawOverlay>(Overlay{}, "inspector_imgui.drawOverlay");
  }

}
