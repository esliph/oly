#pragma once

#include "oly/app/plugin.hpp"

namespace oly::kinematics {

  // Test plugin whose install adds nothing: the tests count how many times setUpGame installs it.
  class Plugin : public app::Plugin {
   public:
    void install(app::Engine& engine) override;

    static int installCount() noexcept;
  };

}
