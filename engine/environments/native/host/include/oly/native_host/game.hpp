#pragma once

#include <memory>
#include <type_traits>

#include "oly/app/engine.hpp"
#include "oly/app/plugin_configs.hpp"
#include "oly/native_host/detail/distribution.hpp"
#include "oly/native_host/run.hpp"
#include "oly/native_host/window.hpp"

namespace oly::native_host {
  // The game itself: its window, its engine configuration and its own state. runGame constructs it before the
  // Engine and destroys it after, so a resource may keep a pointer to it.
  class Game {
   private:
    WindowConfig window_;
    oly::app::EngineConfig engine_;

   public:
    // The default engine uses every core of the machine (threadCount 0); a game that wants one thread passes its own config.
    explicit Game(WindowConfig window, oly::app::EngineConfig engine = {.threadCount = 0});
    virtual ~Game() = default;
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    const WindowConfig& windowConfig() const noexcept;
    const oly::app::EngineConfig& engineConfig() const noexcept;

    // Called once, after the Window is installed and before setUpGame: the game sets the Config of the plugins it turns on. The
    // default sets none, so every plugin gets its defaults.
    virtual void configurePlugins(oly::app::PluginConfigs& configs);

    // Called once, on a set-up Engine, before the first frame.
    virtual void onStart(oly::app::Engine& engine, Window& window) = 0;
  };

  // In a distribution (oly::app::buildInfo().distribution) the crash handler is installed and the Engine gets the configuration of
  // detail::distributionConfig. Builds the World and the Engine, opens the window, calls configurePlugins, sets up the game, calls onStart and runs the loop. Does not
  // catch: whatever the game throws reaches the caller. Does not call SDL_Quit: the caller does, before the process ends.
  int runGame(Game& game, RunOptions options = {});

  // Parses --frames, then constructs G and runs it. Returns 64 on a wrong command line and 1 when a std::exception escapes,
  // the constructor's included; otherwise what run returns. Any other thrown value ends the process. Calls SDL_Quit after the game
  // is destroyed, so SDL's state, hints included, does not outlive it.
  template <class G>
  int runGame(int argumentCount, char** arguments) {
    static_assert(std::is_base_of_v<Game, G>, "runGame: the game must derive from oly::native_host::Game");
    static_assert(std::is_default_constructible_v<G>, "runGame: the game must be default constructible");

    return detail::runGameFromCommandLine(argumentCount, arguments, []() -> std::unique_ptr<Game> { return std::make_unique<G>(); });
  }
}
