#include "oly/camera2d/plugin.hpp"

#include <algorithm>

#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/camera2d/schema.generated.hpp"
#include "oly/input/action_map.hpp"

namespace oly::camera2d {

  namespace {

    CameraInput inputOf(const input::ActionMap& actionMap) {
      return CameraInput{actionMap.axis2d(pan), actionMap.button(zoomIn).held, actionMap.button(zoomOut).held};
    }

    void moveCamera(app::Res<Camera> camera, app::Res<const SimulationSettings> settings, app::Res<const CameraBounds> bounds, app::Res<const Viewport> viewport, app::Res<const input::ActionMap> actionMap, const app::StepInfo& step) {
      *camera = advanceCamera(*camera, inputOf(*actionMap), CameraRules{*settings, *bounds, *viewport}, step.fixedDeltaTime);
    }

    void frameCamera(app::Res<Camera> camera, app::Res<const CameraBounds> bounds, app::Res<const Viewport> viewport) {
      *camera = insideBounds(*camera, *bounds, *viewport);
    }

    void extractCamera(app::Res<const Camera> camera, app::Res<const SimulationSettings> settings, app::Res<const CameraBounds> bounds, app::Res<const Viewport> viewport, app::ExtractInto<ExtractedCamera> extracted) {
      extracted->camera = *camera;
      extracted->rules = CameraRules{*settings, *bounds, *viewport};
    }

    // The steps the frame launched read the same action state (the queued input is applied before them), so repeating the step
    // launchedSteps times gives the camera the simulation will extract next frame. A pause stops the steps, and the late camera.
    void advanceLateCamera(app::Extracted<ExtractedCamera> extracted, app::LateActions lateActions, const app::StepInfo& step, app::FrameRes<LateCamera> late) {
      Camera camera = extracted->camera;

      if (!step.paused) {
        const CameraInput input = inputOf(*lateActions);

        for (uint32_t launched = 0; launched < step.launchedSteps; ++launched) {
          camera = advanceCamera(camera, input, extracted->rules, step.fixedDeltaTime);
        }
      }

      late->camera = camera;
    }

  }

  Camera advanceCamera(Camera camera, CameraInput input, const CameraRules& rules, float deltaTime) {
    const SimulationSettings& settings = rules.settings;
    OLY_ASSERT(settings.minimumZoom > 0.0f && settings.maximumZoom >= settings.minimumZoom, "advanceCamera: SimulationSettings minimumZoom={:g} maximumZoom={:g} is not a zoom range above 0",
               static_cast<double>(settings.minimumZoom), static_cast<double>(settings.maximumZoom));

    camera.x += input.pan.x * settings.panSpeed / camera.zoom * deltaTime;
    camera.y += input.pan.y * settings.panSpeed / camera.zoom * deltaTime;

    if (input.zoomIn) {
      camera.zoom *= 1.0f + settings.zoomRate * deltaTime;
    }

    if (input.zoomOut) {
      camera.zoom /= 1.0f + settings.zoomRate * deltaTime;
    }

    camera.zoom = std::clamp(camera.zoom, settings.minimumZoom, settings.maximumZoom);

    return insideBounds(camera, rules.bounds, rules.viewport);
  }

  Plugin::Plugin(Config config)
    : config_(config) {
  }

  void Plugin::install(app::Engine& engine) {
    if (engine.world().tryResource<Camera>() == nullptr) {
      engine.world().insertResource(Camera{0.0f, 0.0f, 1.0f});
    }

    if (engine.world().tryResource<Viewport>() == nullptr) {
      engine.world().insertResource(Viewport{});
    }

    if (engine.world().tryResource<SimulationSettings>() == nullptr) {
      engine.world().insertResource(config_.simulation);
    }

    if (engine.world().tryResource<CameraBounds>() == nullptr) {
      engine.world().insertResource(Unbounded);
    }

    engine.addSystem<&moveCamera>(app::Update{}, "moveCamera");

    engine.addPhase<Framing>(app::FixedStep{}).after<app::UpdateAfter>();
    engine.addSystem<&frameCamera>(Framing{}, "frameCamera");

    engine.addSnapshot<ExtractedCamera>();
    engine.insertFrameResource(LateCamera{*engine.world().tryResource<Camera>()});

    engine.addPhase<LateView>(app::Frame{}).before<app::Render>();
    engine.addSystem<&extractCamera>(app::Extract{}, "extractCamera");
    engine.addSystem<&advanceLateCamera>(LateView{}, "advanceLateCamera");
  }

}
