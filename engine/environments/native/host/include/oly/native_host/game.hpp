#pragma once

#include <memory>
#include <type_traits>

#include "oly/app/engine.hpp"
#include "oly/app/plugin_configs.hpp"
#include "oly/native_host/detail/distribution.hpp"
#include "oly/native_host/run.hpp"
#include "oly/native_host/window.hpp"

namespace oly::native_host {

  // Constructed before the Engine and destroyed after it, so a resource may keep a pointer to the game.
  class Game {
   private:
    WindowConfig window_;
    oly::app::EngineConfig engine_;

   public:
    // threadCount 0 uses every core of the machine.
    explicit Game(WindowConfig window, oly::app::EngineConfig engine = {.threadCount = 0});
    virtual ~Game() = default;
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    const WindowConfig& windowConfig() const noexcept;
    const oly::app::EngineConfig& engineConfig() const noexcept;

    // Called once, after the Window is installed and before setUpGame. A plugin whose Config is not set gets its defaults.
    virtual void configurePlugins(oly::app::PluginConfigs& configs);

    // Called once, on a set-up Engine, before the first frame.
    virtual void onStart(oly::app::Engine& engine, Window& window) = 0;

    // Called once when the loop returns, with the Engine and the window alive; not called when an exception escaped before. What
    // it throws leaves runGame.
    virtual void onEnd(oly::app::Engine& engine);
  };

  // Does not catch: whatever the game throws reaches the caller. Does not call SDL_Quit: the caller does, before the process ends.
  // In a distribution it installs the crash handler and the Engine gets the configuration of detail::distributionConfig.
  int runGame(Game& game, RunOptions options = {});

  // Returns 64 on a wrong command line and 1 when a std::exception escapes, the constructor's included; any other thrown value
  // ends the process. Calls SDL_Quit after the game is destroyed, so SDL's state, hints included, does not outlive it.
  template <class G>
  int runGame(int argumentCount, char** arguments) {
    static_assert(std::is_base_of_v<Game, G>, "runGame: the game must derive from oly::native_host::Game");
    static_assert(std::is_default_constructible_v<G>, "runGame: the game must be default constructible");

    return detail::runGameFromCommandLine(argumentCount, arguments, []() -> std::unique_ptr<Game> { return std::make_unique<G>(); });
  }

}
