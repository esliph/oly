#include "oly/inspector_imgui/plugin.hpp"

#include "frontend.hpp"
#include "oly/app/engine.hpp"
#include "oly/inspector/plugin.hpp"
#include "oly/native_host/surface.hpp"

namespace oly::inspector_imgui {
  namespace {
    void drawOverlay(ecs::World& world, const app::StepInfo& step) {
      detail::Frontend* frontend = world.resource<detail::FrontendHandle>().frontend;
      if (frontend != nullptr) {
        frontend->draw(step);
      }
    }
  }

  Plugin::Plugin() = default;

  Plugin::~Plugin() = default;

  void Plugin::install(app::Engine& engine) {
    native_host::Surface* surface = engine.world().tryResource<native_host::Surface>();

    if (surface == nullptr) {
      return;
    }

    frontend_ = std::make_unique<detail::Frontend>(engine, *surface, engine.plugin<inspector::Plugin>());
    detail::FrontendHandle* handle = engine.world().tryResource<detail::FrontendHandle>();
    if (handle != nullptr) {
      handle->frontend = frontend_.get();
    } else {
      engine.world().insertResource(detail::FrontendHandle{frontend_.get()});
    }

    engine.addPhase<Overlay>(app::Frame{}).after<app::Render>();
    engine.addSystem<&drawOverlay>(Overlay{}, "inspector_imgui.drawOverlay");
  }
}
