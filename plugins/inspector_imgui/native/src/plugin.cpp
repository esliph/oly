#include "oly/inspector_imgui/plugin.hpp"

#include "frontend.hpp"
#include "oly/app/engine.hpp"
#include "oly/inspector/plugin.hpp"
#include "oly/native_host/surface.hpp"

namespace oly::inspector_imgui {
  namespace {
    struct FrontendHandle {
      detail::Frontend* frontend;
    };

    void drawOverlay(ecs::World& world, const app::StepInfo& step) {
      world.resource<FrontendHandle>().frontend->draw(step);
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
    engine.world().insertResource(FrontendHandle{frontend_.get()});
    engine.addPhase<Overlay>(app::Frame{}).after<app::Render>();
    engine.addSystem<&drawOverlay>(Overlay{}, "inspector_imgui.drawOverlay");
  }
}
