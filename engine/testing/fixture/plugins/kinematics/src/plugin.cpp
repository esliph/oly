#include "oly/kinematics/plugin.hpp"

namespace oly::kinematics {

  namespace {

    int installs = 0;

  }

  void Plugin::install(app::Engine&) {
    ++installs;
  }

  int Plugin::installCount() noexcept {
    return installs;
  }

}
