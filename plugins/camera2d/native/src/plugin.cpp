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

    CameraInput inputOf(const input::ActionMap& actionMap) {
      return CameraInput{actionMap.axis2d(pan), actionMap.button(zoomIn).held, actionMap.button(zoomOut).held};
    }

    void moveCamera(app::Res<Camera> camera, app::Res<const input::ActionMap> actionMap, const app::StepInfo& step) {
      *camera = advanceCamera(*camera, inputOf(*actionMap), step.fixedDeltaTime);
    }

    void extractCamera(app::Res<const Camera> camera, app::ExtractInto<ExtractedCamera> extracted) {
      extracted->camera = *camera;
    }

    // The steps the frame launched read the same action state (the queued input is applied before them), so repeating the step
    // launchedSteps times gives the camera the simulation will extract next frame. A pause stops the steps, and the late camera.
    void advanceLateCamera(app::Extracted<ExtractedCamera> extracted, app::LateActions lateActions, const app::StepInfo& step, app::FrameRes<LateCamera> late) {
      Camera camera = extracted->camera;

      if (!step.paused) {
        const CameraInput input = inputOf(*lateActions);

        for (uint32_t launched = 0; launched < step.launchedSteps; ++launched) {
          camera = advanceCamera(camera, input, step.fixedDeltaTime);
        }
      }

      late->camera = camera;
    }

  }

  Camera advanceCamera(Camera camera, CameraInput input, float deltaTime) {
    camera.x += input.pan.x * PanSpeed / camera.zoom * deltaTime;
    camera.y += input.pan.y * PanSpeed / camera.zoom * deltaTime;

    if (input.zoomIn) {
      camera.zoom *= 1.0f + ZoomRate * deltaTime;
    }

    if (input.zoomOut) {
      camera.zoom /= 1.0f + ZoomRate * deltaTime;
    }

    camera.zoom = std::clamp(camera.zoom, MinimumZoom, MaximumZoom);

    return camera;
  }

  void Plugin::install(app::Engine& engine) {
    if (engine.world().tryResource<Camera>() == nullptr) {
      engine.world().insertResource(Camera{0.0f, 0.0f, 1.0f});
    }

    if (engine.world().tryResource<Viewport>() == nullptr) {
      engine.world().insertResource(Viewport{});
    }

    engine.addSystem<&moveCamera>(app::Update{}, "moveCamera");

    engine.addSnapshot<ExtractedCamera>();
    engine.insertFrameResource(LateCamera{*engine.world().tryResource<Camera>()});

    engine.addPhase<LateView>(app::Frame{}).before<app::Render>();
    engine.addSystem<&extractCamera>(app::Extract{}, "extractCamera");
    engine.addSystem<&advanceLateCamera>(LateView{}, "advanceLateCamera");
  }

}
