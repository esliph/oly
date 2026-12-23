#pragma once

#include <cstdint>

#include "oly/app/plugin.hpp"
#include "oly/app/system.hpp"

namespace oly::lights {

  struct PressCount {
    uint32_t value = 0;
  };

  class Plugin : public app::Plugin {
   private:
    app::SystemId system_ = 0;

   public:
    void install(app::Engine& engine) override;

    // SystemIds are dense in registration order, so they show the install order.
    app::SystemId system() const noexcept {
      return system_;
    }
  };

}
