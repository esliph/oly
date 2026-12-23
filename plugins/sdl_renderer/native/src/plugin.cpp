#include "oly/sdl_renderer/plugin.hpp"

#include <memory>

#include "oly/app/engine.hpp"
#include "oly/sdl_renderer/device.hpp"

namespace oly::sdl_renderer {

  void Plugin::install(app::Engine& engine) {
    engine.provideFrameService<app::GpuDevice, Device>("sdl_renderer", [](app::Engine& owner) -> std::unique_ptr<Device> {
      app::HostWindow* window = owner.frameService<app::HostWindow>();

      if (window == nullptr) {
        return nullptr;
      }

      return std::make_unique<Device>(*window);
    });
  }

}
