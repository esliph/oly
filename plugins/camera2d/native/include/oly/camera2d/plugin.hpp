#pragma once

#include "oly/app/plugin.hpp"
#include "oly/camera2d/bounds.hpp"
#include "oly/camera2d/schema.generated.hpp"
#include "oly/camera2d/shake.hpp"
#include "oly/camera2d/view.hpp"
#include "oly/input/action_map.hpp"

namespace oly::camera2d {

  struct CameraInput {
    input::Axis2dState pan;
    bool zoomIn;
    bool zoomOut;
  };

  // A World resource, out of the save: a game may change it between two steps.
  struct SimulationSettings {
    float panSpeed = 400.0f;
    float zoomRate = 1.5f;
    float minimumZoom = 0.05f;
    float maximumZoom = 8.0f;
    // The spring that follows the CameraTarget, as math::springStep takes it; a frequency of 0 holds the camera on the target.
    float followFrequency = 2.0f;
    float followDamping = 0.8f;
  };

  struct Config {
    SimulationSettings simulation = {};
    FrameSettings frame = {};
  };

  // What advanceCamera obeys besides the input.
  struct CameraRules {
    SimulationSettings settings;
    CameraBounds bounds = Unbounded;
    Viewport viewport{};
    // With a CameraTarget the pan does nothing.
    bool following = false;
  };

  // The next Framing with a target places the camera on it, with no spring.
  inline void requestCut(CameraFollow& follow) {
    follow.cutRequested = 1;
  }

  // moveCamera and the late camera both call it, so with no CameraTarget the late camera is the camera the simulation extracts next frame, bit for bit.
  Camera advanceCamera(Camera camera, CameraInput input, const CameraRules& rules, float deltaTime);

  // The render phases read it as Extracted<ExtractedCamera>.
  struct ExtractedCamera {
    Camera camera{};
    CameraRules rules{};
    float trauma = 0.0f;
  };

  // The Camera a game draws with: its render systems read it as FrameRes<const LateCamera>. The World's Camera stays the
  // simulation's, and only the offset of the shake, in world units, is added where the game draws.
  struct LateCamera {
    Camera camera{};
    math::Vector2 offset{};
  };

  // The render phase of the late camera, before app::Render.
  struct LateView {};

  // The fixed-step phase after app::UpdateAfter that puts the camera in its place for the step: it follows the CameraTarget,
  // limits the result with what the game wrote until then and decays the
  // trauma of the shake.
  struct Framing {};

  // Inserts a Camera, a Viewport, the SimulationSettings, the CameraBounds, the CameraFollow and the CameraShake only when the
  // World has none, so two Engines on one World share them. The FrameSettings are a frame resource of each Engine.
  class Plugin final : public app::Plugin {
   private:
    camera2d::Config config_;

   public:
    using Config = camera2d::Config;

    explicit Plugin(Config config = {});

    void install(app::Engine& engine) override;
  };

}
