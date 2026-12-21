#pragma once

#include <filesystem>
#include <memory>

#include "oly/app/engine.hpp"

namespace oly::native_host {
  class Game;

  namespace detail {
    // Empty when SDL cannot tell.
    std::filesystem::path executableFolder();

    // What a packaged game changes in the engine's configuration: a relative assetRoot is under the executable's folder, not
    // under the working folder, and hot reload is off since a player's files do not change while the game runs. assetRoot is UTF-8.
    oly::app::EngineConfig distributionConfig(oly::app::EngineConfig config, const std::filesystem::path& folder);

    using ShowMessage = void (*)(const char* title, const char* message);

    // An SDL message box: a packaged game on Windows has no console to print the error to.
    void showMessageBox(const char* title, const char* message);

    int runGameFromCommandLine(int argumentCount, char** arguments, std::unique_ptr<Game> (*construct)(), ShowMessage show = &showMessageBox);
  }
}
