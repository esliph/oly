#pragma once

#include "oly/app/engine.hpp"
#include "oly/render2d/atlas.hpp"

namespace enxame {

  // The fixed-step phase of the window build's own systems, after app::UpdateAfter: they read what the game's systems write.
  struct WindowSync {};

  // A World resource of the window build only.
  struct WindowAtlas {
    oly::assets::Handle<oly::render2d::Atlas> handle;
  };

  // Adds the system that gives a Sprite to every drawn entity without one, in WindowSync, which must be declared.
  void addWindowSprites(oly::app::Engine& engine);

}
