#pragma once

#include "oly/app/plugin.hpp"
#include "oly/camera2d/schema.generated.hpp"
#include "oly/input/action_map.hpp"

namespace oly::camera2d {
  // What moves the camera in one step: the pan axis and the two zoom buttons.
  struct CameraInput {
    input::Vector2 pan;
    bool zoomIn;
    bool zoomOut;
  };

  // The camera after one step of deltaTime seconds under input. moveCamera and the late camera both call it, so the late camera
  // is the camera the simulation extracts next frame, bit for bit.
  Camera advanceCamera(Camera camera, CameraInput input, float deltaTime);

  // The Camera that app::Extract copied from the World: the render phases read it as Extracted<ExtractedCamera>.
  struct ExtractedCamera {
    Camera camera{};
  };

  // The Camera a game draws with, a frame resource: the extracted one advanced by the fixed steps the frame launched, with the
  // action state those steps read. A game's render systems read it as FrameRes<const LateCamera>; the World's Camera stays the
  // simulation's.
  struct LateCamera {
    Camera camera{};
  };

  // The render phase of the late camera, before app::Render.
  struct LateView {};

  // Installs the Camera, a World resource that the schema declares, when the World has none (so two Engines on one World share
  // one), and the system moveCamera in app::Update, which pans and zooms it from the actions pan, zoomIn and zoomOut. Adds the
  // snapshot ExtractedCamera, the frame resource LateCamera and their two systems, in app::Extract and in LateView. Games set
  // Camera directly.
  class Plugin final : public app::Plugin {
   public:
    void install(app::Engine& engine) override;
  };
}
