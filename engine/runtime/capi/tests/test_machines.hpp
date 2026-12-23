#pragma once

#include <array>
#include <string_view>

#include "oly/app/machine.hpp"

namespace capitest {

  struct CapiGame {};

}

namespace oly::app {

  template <>
  struct MachineDefinition<capitest::CapiGame> {
    static constexpr std::string_view qualifiedName = "capitest::capiGame";
    static constexpr std::array<std::string_view, 2> states = {"capitest::capiMenu", "capitest::capiPlaying"};
  };

}

// The machine the hand-written test registry declares; ids are per process, so they are never literals.
inline oly::app::Machine capiGame() {
  return oly::app::machineOf<capitest::CapiGame>();
}
