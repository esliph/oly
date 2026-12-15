#pragma once

#include "oly/app/plugin.hpp"

namespace oly::render2d {
  // Provides the GpuDevice role as "render2d". The device opens on the HostWindow when the role resolves; with no HostWindow
  // (a headless run) the role has no provider and the frames run unbracketed.
  class Plugin final : public app::Plugin {
   public:
    void install(app::Engine& engine) override;
  };
}
