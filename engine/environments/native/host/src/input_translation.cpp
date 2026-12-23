#include "oly/native_host/detail/input_translation.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <optional>

#include "oly/app/engine.hpp"
#include "oly/input/input_queue.hpp"
#include "oly/native_host/keys.hpp"
#include "oly/native_host/window.hpp"

namespace oly::native_host::detail {

  namespace {

    using oly::input::MouseButton;

    std::optional<MouseButton> mouseButtonOf(uint8_t button) {
      switch (button) {
        case SDL_BUTTON_LEFT:
          return MouseButton::Left;
        case SDL_BUTTON_RIGHT:
          return MouseButton::Right;
        case SDL_BUTTON_MIDDLE:
          return MouseButton::Middle;
        default:
          return std::nullopt;
      }
    }

    bool insideLogicalArea(const Window& window, float x, float y) {
      const app::Extent logical = window.logicalSize();
      return x >= 0.0f && y >= 0.0f && x < static_cast<float>(logical.width) && y < static_cast<float>(logical.height);
    }

    LogicalPoint pointInLogicalArea(const Window& window, float x, float y) {
      const float pixelDensity = SDL_GetWindowPixelDensity(window.window());
      return detail::toLogical(window.pixelSize(), window.logicalSize(), pixelDensity, x, y);
    }

  }

  LogicalPoint toLogical(app::Extent pixels, app::Extent logical, float pixelDensity, float x, float y) noexcept {
    const app::Viewport viewport = app::letterbox(pixels, logical);

    if (viewport.width <= 0.0f || viewport.height <= 0.0f) {
      return {x, y};
    }

    return {(x * pixelDensity - viewport.x) * static_cast<float>(logical.width) / viewport.width,
            (y * pixelDensity - viewport.y) * static_cast<float>(logical.height) / viewport.height};
  }

  bool InputTranslation::apply(oly::app::Engine& engine, const Window& window, SDL_Event& event) {
    oly::input::InputQueue& input = engine.hostInput();

    switch (event.type) {
      case SDL_EVENT_QUIT:
      case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        return false;
      case SDL_EVENT_KEY_DOWN:
        if (const std::optional<oly::input::PhysicalButton> button = keyButtonOf(event.key.scancode); button && !event.key.repeat) {
          input.buttonDown(*button);
        }

        break;
      case SDL_EVENT_KEY_UP:
        if (const std::optional<oly::input::PhysicalButton> button = keyButtonOf(event.key.scancode)) {
          input.buttonUp(*button);
        }

        break;
      case SDL_EVENT_MOUSE_MOTION: {
        const LogicalPoint point = pointInLogicalArea(window, event.motion.x, event.motion.y);

        input.pointerMove(point.x, point.y);
      }

      break;
      case SDL_EVENT_MOUSE_BUTTON_DOWN:
        pressMouse(engine, window, event);
        break;
      case SDL_EVENT_MOUSE_BUTTON_UP:
        releaseMouse(engine, event);
        break;
      case SDL_EVENT_WINDOW_FOCUS_LOST:
        input.releaseAll();
        pressedMouseButtons_.clear();

        break;
      case SDL_EVENT_WINDOW_MINIMIZED:
      case SDL_EVENT_WINDOW_HIDDEN:
      case SDL_EVENT_WINDOW_OCCLUDED:
        setHidden(engine, true);
        break;
      case SDL_EVENT_WINDOW_RESTORED:
      case SDL_EVENT_WINDOW_SHOWN:
      case SDL_EVENT_WINDOW_EXPOSED:
        setHidden(engine, false);
        break;
      default:
        break;
    }

    return true;
  }

  bool InputTranslation::hidden() const noexcept {
    return hidden_;
  }

  void InputTranslation::setHidden(oly::app::Engine& engine, bool hidden) {
    if (hidden == hidden_) {
      return;
    }

    hidden_ = hidden;
    engine.setHidden(hidden);
  }

  void InputTranslation::pressMouse(oly::app::Engine& engine, const Window& window, SDL_Event& event) {
    const LogicalPoint point = pointInLogicalArea(window, event.button.x, event.button.y);

    engine.hostInput().pointerMove(point.x, point.y);

    const std::optional<MouseButton> button = mouseButtonOf(event.button.button);

    if (!button || !insideLogicalArea(window, point.x, point.y)) {
      return;
    }

    engine.hostInput().buttonDown(*button);
    pressedMouseButtons_.push_back(*button);
  }

  void InputTranslation::releaseMouse(oly::app::Engine& engine, SDL_Event& event) {
    const std::optional<MouseButton> button = mouseButtonOf(event.button.button);

    if (!button) {
      return;
    }

    const auto pressed = std::find(pressedMouseButtons_.begin(), pressedMouseButtons_.end(), *button);

    if (pressed == pressedMouseButtons_.end()) {
      return;
    }

    pressedMouseButtons_.erase(pressed);
    engine.hostInput().buttonUp(*button);
  }

}
