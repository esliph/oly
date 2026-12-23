#pragma once

#include "oly/app/plugin.hpp"
#include "oly/camera2d/schema.generated.hpp"
#include "oly/camera2d/view.hpp"
#include "oly/input/action_map.hpp"

namespace oly::camera2d {

  struct CameraInput {
    input::Vector2 pan;
    bool zoomIn;
    bool zoomOut;
  };

  // A World resource, out of the save: a game may change it between two steps.
  struct SimulationSettings {
    float panSpeed = 400.0f;
    float zoomRate = 1.5f;
    float minimumZoom = 0.05f;
    float maximumZoom = 8.0f;
  };

  struct Config {
    SimulationSettings simulation = {};
  };

  // What advanceCamera obeys besides the input.
  struct CameraRules {
    SimulationSettings settings;
  };

  // moveCamera and the late camera both call it, so the late camera is the camera the simulation extracts next frame, bit for bit.
  Camera advanceCamera(Camera camera, CameraInput input, const CameraRules& rules, float deltaTime);

  // The render phases read it as Extracted<ExtractedCamera>.
  struct ExtractedCamera {
    Camera camera{};
    CameraRules rules{};
  };

  // The Camera a game draws with: its render systems read it as FrameRes<const LateCamera>. The World's Camera stays the
  // simulation's.
  struct LateCamera {
    Camera camera{};
  };

  // The render phase of the late camera, before app::Render.
  struct LateView {};

  // Inserts a Camera, a Viewport and the SimulationSettings only when the World has none, so two Engines on one World share them.
  class Plugin final : public app::Plugin {
   private:
    camera2d::Config config_;

   public:
    using Config = camera2d::Config;

    explicit Plugin(Config config = {});

    void install(app::Engine& engine) override;
  };

}
