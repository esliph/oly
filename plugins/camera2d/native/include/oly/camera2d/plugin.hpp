#pragma once

#include "oly/app/plugin.hpp"
#include "oly/camera2d/schema.generated.hpp"

namespace oly::camera2d {
  // Installs the Camera, a World resource that the schema declares, when the World has none (so two Engines on one World share
  // one), and the system moveCamera in app::Update, which pans and zooms it from the actions pan, zoomIn and zoomOut. Games set
  // Camera directly.
  class Plugin final : public app::Plugin {
   public:
    void install(app::Engine& engine) override;
  };
}
