#pragma once

#include "oly/app/plugin.hpp"

namespace tagger {
  struct Installed {};

  class Plugin final : public oly::app::Plugin {
   public:
    void install(oly::app::Engine& engine) override;
  };
}
