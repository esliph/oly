#include "oly/camera2d/plugin.hpp"

#include <algorithm>

#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/camera2d/schema.generated.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/input/action_map.hpp"
#include "oly/math/spring.hpp"

namespace oly::camera2d {

  namespace {

    using Targets = app::Query<const essentials2d::WorldTransform, ecs::With<CameraTarget>>;

    void followTarget(Camera& camera, CameraFollow& follow, const essentials2d::WorldTransform& target, const SimulationSettings& settings, float deltaTime) {
      const bool isHeld = follow.cutRequested != 0 || settings.followFrequency == 0.0f;

      if (isHeld) {
        camera.x = target.x;
        camera.y = target.y;
        follow.velocity = math::Vector2{0.0f, 0.0f};
        follow.cutRequested = 0;

        return;
      }

      const math::SpringStep spring = math::springStep(settings.followFrequency, settings.followDamping, deltaTime);

      math::advanceSpring(spring, camera.x, follow.velocity.x, target.x);
      math::advanceSpring(spring, camera.y, follow.velocity.y, target.y);
    }

    CameraInput inputOf(const input::ActionMap& actionMap) {
      return CameraInput{actionMap.axis2d(pan), actionMap.button(zoomIn).held, actionMap.button(zoomOut).held};
    }

    void moveCamera(Targets targets, app::Res<Camera> camera, app::Res<const SimulationSettings> settings, app::Res<const CameraBounds> bounds, app::Res<const Viewport> viewport, app::Res<const input::ActionMap> actionMap, const app::StepInfo& step) {
      *camera = advanceCamera(*camera, inputOf(*actionMap), CameraRules{*settings, *bounds, *viewport, targets.trySingle().has_value()}, step.fixedDeltaTime);
    }

    void frameCamera(Targets targets, app::Res<Camera> camera, app::Res<CameraFollow> follow, app::Res<const SimulationSettings> settings, app::Res<const CameraBounds> bounds, app::Res<const Viewport> viewport, const app::StepInfo& step) {
      const auto target = targets.trySingle();

      if (target) {
        followTarget(*camera, *follow, std::get<1>(*target), *settings, step.fixedDeltaTime);
      } else {
        follow->velocity = math::Vector2{0.0f, 0.0f};
      }

      const Camera limited = insideBounds(*camera, *bounds, *viewport);

      // An axis the limit stops loses its velocity, so the camera leaves the edge with no delay.
      if (limited.x != camera->x) {
        follow->velocity.x = 0.0f;
      }

      if (limited.y != camera->y) {
        follow->velocity.y = 0.0f;
      }

      *camera = limited;
    }

    void decayShake(app::Res<CameraShake> shake, const app::StepInfo& step) {
      shake->trauma = std::max(std::clamp(shake->trauma, 0.0f, 1.0f) - step.fixedDeltaTime, 0.0f);
    }

    void extractCamera(Targets targets, app::Res<const Camera> camera, app::Res<const CameraShake> shake, app::Res<const SimulationSettings> settings, app::Res<const CameraBounds> bounds, app::Res<const Viewport> viewport, app::ExtractInto<ExtractedCamera> extracted) {
      extracted->camera = *camera;
      extracted->trauma = shake->trauma;
      extracted->rules = CameraRules{*settings, *bounds, *viewport, targets.trySingle().has_value()};
    }

    // The steps the frame launched read the same action state (the queued input is applied before them), so repeating the step
    // launchedSteps times gives the camera the simulation will extract next frame. A pause stops the steps, and the late camera.
    void advanceLateCamera(app::Extracted<ExtractedCamera> extracted, app::FrameRes<const FrameSettings> settings, app::LateActions lateActions, const app::StepInfo& step, app::FrameRes<LateCamera> late) {
      Camera camera = extracted->camera;

      if (!step.paused) {
        const CameraInput input = inputOf(*lateActions);

        for (uint32_t launched = 0; launched < step.launchedSteps; ++launched) {
          camera = advanceCamera(camera, input, extracted->rules, step.fixedDeltaTime);
        }
      }

      // Paused, the clock stands still and the interpolation does not count, so the offset stands still too.
      const double time = step.paused ? step.time : step.time + step.interpolation * step.fixedDeltaTime;

      late->camera = camera;
      late->offset = shakeOffset(extracted->trauma, camera.zoom, time, *settings);
    }

  }

  Camera advanceCamera(Camera camera, CameraInput input, const CameraRules& rules, float deltaTime) {
    const SimulationSettings& settings = rules.settings;
    OLY_ASSERT(settings.minimumZoom > 0.0f && settings.maximumZoom >= settings.minimumZoom, "advanceCamera: SimulationSettings minimumZoom={:g} maximumZoom={:g} is not a zoom range above 0",
               static_cast<double>(settings.minimumZoom), static_cast<double>(settings.maximumZoom));

    if (!rules.following) {
      camera.x += input.pan.x * settings.panSpeed / camera.zoom * deltaTime;
      camera.y += input.pan.y * settings.panSpeed / camera.zoom * deltaTime;
    }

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

    if (engine.world().tryResource<CameraFollow>() == nullptr) {
      engine.world().insertResource(CameraFollow{math::Vector2{0.0f, 0.0f}, 0});
    }

    if (engine.world().tryResource<CameraShake>() == nullptr) {
      engine.world().insertResource(CameraShake{0.0f});
    }

    engine.addSystem<&moveCamera>(app::Update{}, "moveCamera");

    engine.addPhase<Framing>(app::FixedStep{}).after<app::UpdateAfter>();
    engine.addSystem<&frameCamera>(Framing{}, "frameCamera");
    engine.addSystem<&decayShake>(Framing{}, "decayShake");

    engine.addSnapshot<ExtractedCamera>();
    engine.insertFrameResource(LateCamera{*engine.world().tryResource<Camera>(), math::Vector2{0.0f, 0.0f}});
    engine.insertFrameResource(config_.frame);

    engine.addPhase<LateView>(app::Frame{}).before<app::Render>();
    engine.addSystem<&extractCamera>(app::Extract{}, "extractCamera");
    engine.addSystem<&advanceLateCamera>(LateView{}, "advanceLateCamera");
  }

}
