#include "oly/native_host/run.hpp"

#include <SDL3/SDL.h>

#include "oly/ecs/world.hpp"
#include "oly/native_host/detail/input_translation.hpp"
#include "oly/native_host/window.hpp"

namespace oly::native_host {

  namespace {

    constexpr int HiddenWaitMilliseconds = 100;

    // False when the window was closed.
    bool applyEvent(detail::InputTranslation& translation, oly::app::Engine& engine, Window& window, SDL_Event& event) {
      return window.offer(event) || translation.apply(engine, window, event);
    }

    bool applyPendingEvents(detail::InputTranslation& translation, oly::app::Engine& engine, Window& window) {
      SDL_Event event;

      // A minimized window has no vsync to pace the loop.
      const bool closedWhileHidden = translation.hidden() && SDL_WaitEventTimeout(&event, HiddenWaitMilliseconds) && !applyEvent(translation, engine, window, event);

      if (closedWhileHidden) {
        return false;
      }

      while (SDL_PollEvent(&event)) {
        if (!applyEvent(translation, engine, window, event)) {
          return false;
        }
      }

      return true;
    }

    double secondsAtFrame(const RunOptions& options, uint64_t frame) {
      if (options.frameSeconds > 0.0) {
        return static_cast<double>(frame) * options.frameSeconds;
      }

      return static_cast<double>(SDL_GetTicksNS()) / 1e9;
    }

  }

  int run(oly::app::Engine& engine, Window& window, RunOptions options) {
    detail::InputTranslation translation;
    uint64_t frames = 0;

    while (options.maxFrames == 0 || frames < options.maxFrames) {
      if (!applyPendingEvents(translation, engine, window)) {
        break;
      }

      engine.frame(secondsAtFrame(options, frames));
      ++frames;
    }

    return 0;
  }

}
