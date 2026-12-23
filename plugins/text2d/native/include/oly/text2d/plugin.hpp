#pragma once

#include "oly/app/plugin.hpp"
#include "oly/text2d/schema.generated.hpp"

namespace oly::text2d {

  // Registers the font loaders. It adds no system.
  class Plugin final : public app::Plugin {
   public:
    void install(app::Engine& engine) override;
  };

}
