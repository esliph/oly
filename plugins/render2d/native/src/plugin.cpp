#include "oly/render2d/plugin.hpp"

#include <memory>

#include "oly/app/engine.hpp"
#include "oly/render2d/device.hpp"

namespace oly::render2d {
  void Plugin::install(app::Engine& engine) {
    engine.provideFrameService<app::GpuDevice, Device>("render2d", [](app::Engine& owner) -> std::unique_ptr<Device> {
      app::HostWindow* window = owner.frameService<app::HostWindow>();

      if (window == nullptr) {
        return nullptr;
      }

      return std::make_unique<Device>(*window);
    });
  }
}
