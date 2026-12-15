#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "oly/app/host_devices.hpp"

struct SDL_Window;
union SDL_Event;

namespace oly::app {
  class Engine;
}

namespace oly::native_host {
  struct WindowConfig {
    std::string title;
    int width;
    int height;
  };

  // Returns true when it consumed the event. Called with every event, whatever the other filters answered.
  using EventFilter = bool (*)(void* userData, const SDL_Event& event);
  using EventFilterId = uint32_t;

  // Opens only the window; the GPU device is a frame service a plugin provides. Movable, so the Engine can own it as a frame
  // resource; a moved-from Window closes nothing.
  class Window final : public app::HostWindow {
   private:
    struct Registration {
      EventFilterId id;
      EventFilter filter;
      void* userData;
    };

    SDL_Window* window_ = nullptr;
    app::Extent logicalSize_;
    std::vector<Registration> filters_;
    EventFilterId nextId_ = 1;
    bool offering_ = false;

   public:
    // Throws std::runtime_error with SDL's message if SDL cannot start its video subsystem or create the window.
    explicit Window(const WindowConfig& config);
    Window(Window&& other) noexcept;
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    Window& operator=(Window&&) = delete;
    ~Window() override;

    SDL_Window* window() const noexcept;
    void* nativeHandle() const noexcept override;
    app::Extent pixelSize() const noexcept override;
    app::Extent logicalSize() const noexcept override;
    void setLogicalSize(app::Extent size) override;

    // Filters run in registration order. OLY_ASSERT when called from inside a filter.
    EventFilterId addEventFilter(EventFilter filter, void* userData);
    // OLY_ASSERT when called from inside a filter or with an id that is not registered.
    void removeEventFilter(EventFilterId filter);

    // True when a filter consumed the event and the event may be withheld from the action map. Only a key press, a mouse
    // motion and a mouse press may be: a release, a quit, a close, a focus change and a visibility change always pass, so
    // an action cannot stay held because its release was consumed.
    bool offer(const SDL_Event& event);
  };

  // Moves the window into the Engine as a frame resource and provides it as the HostWindow "sdl". runGame calls it before
  // setUpGame; a test that drives its own Engine calls it the same way.
  Window& installWindow(app::Engine& engine, Window window);
}
