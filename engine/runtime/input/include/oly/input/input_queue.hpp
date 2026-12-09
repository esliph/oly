#pragma once

#include <cstdint>
#include <vector>

#include "oly/input/physical_button.hpp"

namespace oly::input {
  class ActionMap;

  // Host input recorded on the frame thread and replayed into an ActionMap at the synchronization point.
  class InputQueue {
   private:
    enum class Kind : uint8_t { ButtonDown,
                                ButtonUp,
                                PointerMove,
                                ReleaseAll };

    struct Entry {
      Kind kind;
      PhysicalButton button;
      float x;
      float y;
    };

    std::vector<Entry> entries_;

   public:
    void buttonDown(PhysicalButton button);
    void buttonUp(PhysicalButton button);
    void pointerMove(float x, float y);
    void releaseAll();

    // In arrival order, then empties the queue; the capacity stays.
    void applyTo(ActionMap& actions);

    bool empty() const noexcept {
      return entries_.empty();
    }
  };
}
