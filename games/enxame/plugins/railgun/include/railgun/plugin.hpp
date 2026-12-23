#pragma once

#include "oly/app/plugin.hpp"

namespace railgun {

  constexpr float SlugSpeed = 600.0f;
  constexpr float SlugLife = 0.5f;

  // The set of the systems of the mod, so a system of the game orders itself against all of them.
  struct Railgun {};

  // On each press of `fire` a slug leaves the camera centre along x; physics2d moves it and the mod destroys it after SlugLife seconds.
  class Plugin final : public oly::app::Plugin {
   public:
    void install(oly::app::Engine& engine) override;
  };

}
