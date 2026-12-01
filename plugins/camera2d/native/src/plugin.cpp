#include "oly/camera2d/plugin.hpp"

#include <algorithm>

#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/camera2d/schema.generated.hpp"
#include "oly/input/action_map.hpp"

namespace oly::camera2d {
  namespace {
    constexpr float PanSpeed = 400.0f;
    constexpr float ZoomRate = 1.5f;
    constexpr float MinimumZoom = 0.05f;
    constexpr float MaximumZoom = 8.0f;

    void moveCamera(app::Res<Camera> camera, app::Res<const input::ActionMap> actionMap, const app::StepInfo& step) {
      const float deltaTime = step.fixedDeltaTime;
      const input::Vector2 panDirection = actionMap->axis2d(pan);

      camera->x += panDirection.x * PanSpeed / camera->zoom * deltaTime;
      camera->y += panDirection.y * PanSpeed / camera->zoom * deltaTime;

      if (actionMap->button(zoomIn).held) {
        camera->zoom *= 1.0f + ZoomRate * deltaTime;
      }

      if (actionMap->button(zoomOut).held) {
        camera->zoom /= 1.0f + ZoomRate * deltaTime;
      }

      camera->zoom = std::clamp(camera->zoom, MinimumZoom, MaximumZoom);
    }
  }

  void Plugin::install(app::Engine& engine) {
    if (engine.world().tryResource<Camera>() == nullptr) {
      engine.world().insertResource(Camera{0.0f, 0.0f, 1.0f});
    }

    engine.addSystem<&moveCamera>(app::Update{}, "moveCamera");
  }
}
