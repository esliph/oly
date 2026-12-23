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

  // moveCamera and the late camera both call it, so the late camera is the camera the simulation extracts next frame, bit for bit.
  Camera advanceCamera(Camera camera, CameraInput input, float deltaTime);

  // The render phases read it as Extracted<ExtractedCamera>.
  struct ExtractedCamera {
    Camera camera{};
  };

  // The Camera a game draws with: its render systems read it as FrameRes<const LateCamera>. The World's Camera stays the
  // simulation's.
  struct LateCamera {
    Camera camera{};
  };

  // The render phase of the late camera, before app::Render.
  struct LateView {};

  // Inserts a Camera and a Viewport only when the World has none, so two Engines on one World share them.
  class Plugin final : public app::Plugin {
   public:
    void install(app::Engine& engine) override;
  };

}
