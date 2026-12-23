#pragma once

#include "oly/app/plugin.hpp"
#include "oly/app/system.hpp"

namespace oly::doubling {

  class Plugin : public app::Plugin {
   private:
    app::SystemId system_ = 0;

   public:
    void install(app::Engine& engine) override;

    app::SystemId system() const noexcept {
      return system_;
    }
  };

}
