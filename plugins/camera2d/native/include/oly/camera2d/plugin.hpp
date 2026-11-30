#pragma once

#include "oly/app/plugin.hpp"

namespace oly::camera2d {
  // The camera of the game, a World resource that install inserts when the World has none, so two Engines on one World share one.
  struct Camera {
    float x = 0.0f;
    float y = 0.0f;
    float zoom = 1.0f;
  };

  // Installs the Camera and the system moveCamera in app::Update, which pans and zooms it from the actions pan, zoomIn and zoomOut. Games set
  // Camera directly; it stays a C++ resource until the schema has resources.
  class Plugin final : public app::Plugin {
   public:
    void install(app::Engine& engine) override;
  };
}
