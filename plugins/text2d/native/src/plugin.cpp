#include "oly/text2d/plugin.hpp"

#include "oly/app/engine.hpp"
#include "oly/assets/store.hpp"
#include "oly/text2d/font.hpp"

namespace oly::text2d {

  void Plugin::install(app::Engine& engine) {
    if (engine.world().tryResource<assets::Assets<Font>>() == nullptr) {
      registerFontLoaders(engine.assets());
    }
  }

}
