#include "oly/inspector_imgui/plugin.hpp"

#include "frontend.hpp"
#include "oly/app/engine.hpp"
#include "oly/inspector/plugin.hpp"
#include "oly/native_host/surface.hpp"

namespace oly::inspector_imgui {
  namespace {
    // Reads and edits the World, so it runs alone in its phase: the panel is built where no simulation step runs.
    void buildPanel(app::FrameRes<const detail::FrontendHandle> handle, const app::StepInfo& step, ecs::World&) {
      if (handle->frontend != nullptr) {
        handle->frontend->build(step);
      }
    }

    void drawOverlay(app::FrameRes<const detail::FrontendHandle> handle) {
      if (handle->frontend != nullptr) {
        handle->frontend->submit();
      }
    }
  }

  Plugin::Plugin() = default;

  Plugin::~Plugin() = default;

  void Plugin::install(app::Engine& engine) {
    native_host::Surface* surface = engine.tryFrameResource<native_host::Surface>();

    if (surface == nullptr) {
      return;
    }

    frontend_ = std::make_unique<detail::Frontend>(engine, *surface, engine.plugin<inspector::Plugin>());
    engine.insertFrameResource(detail::FrontendHandle{frontend_.get()});

    engine.addPhase<Panel>(app::Extraction{}).after<app::Extract>();
    engine.addPhase<Overlay>(app::Frame{}).after<app::Render>();
    engine.addSystem<&buildPanel>(Panel{}, "inspector_imgui.buildPanel");
    engine.addSystem<&drawOverlay>(Overlay{}, "inspector_imgui.drawOverlay");
  }
}
