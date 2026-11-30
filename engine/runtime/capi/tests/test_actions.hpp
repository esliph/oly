#pragma once

#include "oly/input/action_map.hpp"

// The handles of the actions the hand-written test registry declares; ids are per process, so they are never literals.
inline oly::input::ButtonAction capiJump() {
  return oly::input::buttonAction("capitest::capiJump");
}

inline oly::input::Axis2dAction capiMove() {
  return oly::input::axis2dAction("capitest::capiMove");
}

inline oly::input::PointerAction capiAim() {
  return oly::input::pointerAction("capitest::capiAim");
}
