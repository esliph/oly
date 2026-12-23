#pragma once

#include <string>
#include <vector>

namespace oly::app {

  // What Engine::restore did with a save. A refused save leaves the World and the Engine unchanged.
  struct LoadReport {
    std::string refusal; // empty when the save was loaded; otherwise why
    std::vector<std::string> droppedTypes; // qualified names the loading build does not know
    std::vector<std::string> droppedFields; // "<type>.<field>": saved, absent now
    std::vector<std::string> zeroedFields; // "<type>.<field>": absent from the save, zero (or the null entity) now
    std::vector<std::string> droppedMachines; // saved machines the loading build does not know
    std::vector<std::string> startedMachines; // machines the save lacks: they start in their first state
    std::vector<std::string> failedAssets; // "<path>: <error>": saved assets that failed to load again; their handles read Failed

    bool loaded() const noexcept {
      return refusal.empty();
    }
  };

}
