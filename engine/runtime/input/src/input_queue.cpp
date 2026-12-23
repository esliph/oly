#include "oly/input/input_queue.hpp"

#include "oly/input/action_map.hpp"

namespace oly::input {

  void InputQueue::buttonDown(PhysicalButton button) {
    entries_.push_back({Kind::ButtonDown, button, 0.0f, 0.0f});
  }

  void InputQueue::buttonUp(PhysicalButton button) {
    entries_.push_back({Kind::ButtonUp, button, 0.0f, 0.0f});
  }

  void InputQueue::pointerMove(float x, float y) {
    entries_.push_back({Kind::PointerMove, PhysicalButton(0u), x, y});
  }

  void InputQueue::releaseAll() {
    entries_.push_back({Kind::ReleaseAll, PhysicalButton(0u), 0.0f, 0.0f});
  }

  void InputQueue::applyTo(ActionMap& actions) {
    for (const Entry& entry : entries_) {
      switch (entry.kind) {
        case Kind::ButtonDown:
          actions.buttonDown(entry.button);
          break;
        case Kind::ButtonUp:
          actions.buttonUp(entry.button);
          break;
        case Kind::PointerMove:
          actions.pointerMove(entry.x, entry.y);
          break;
        case Kind::ReleaseAll:
          actions.releaseAll();
          break;
      }
    }

    entries_.clear();
  }

}
