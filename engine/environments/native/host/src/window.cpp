#include "oly/native_host/window.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "oly/app/engine.hpp"
#include "oly/core/assert.hpp"

namespace oly::native_host {

  namespace {

    bool withholdable(const SDL_Event& event) {
      return event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_MOUSE_MOTION || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    }

    // The frame resource owns the Window; the frame service only borrows it.
    class BorrowedWindow final : public app::HostWindow {
     private:
      Window& window_;

     public:
      explicit BorrowedWindow(Window& window) noexcept
        : window_(window) {}

      void* nativeHandle() const noexcept override {
        return window_.nativeHandle();
      }

      app::Extent pixelSize() const noexcept override {
        return window_.pixelSize();
      }

      app::Extent logicalSize() const noexcept override {
        return window_.logicalSize();
      }

      void setLogicalSize(app::Extent size) override {
        window_.setLogicalSize(size);
      }
    };

  }

  Window::Window(const WindowConfig& config)
    : logicalSize_{static_cast<uint32_t>(config.width), static_cast<uint32_t>(config.height)} {
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
      throw std::runtime_error(std::string("SDL_InitSubSystem(video): ") + SDL_GetError());
    }

    window_ = SDL_CreateWindow(config.title.c_str(), config.width, config.height, SDL_WINDOW_RESIZABLE);

    if (window_ == nullptr) {
      const std::string message = SDL_GetError();

      SDL_QuitSubSystem(SDL_INIT_VIDEO);

      throw std::runtime_error("SDL window: " + message);
    }
  }

  Window::Window(Window&& other) noexcept
    : window_(std::exchange(other.window_, nullptr)),
      logicalSize_(other.logicalSize_),
      filters_(std::move(other.filters_)),
      nextId_(other.nextId_),
      offering_(other.offering_) {}

  Window::~Window() {
    if (window_ == nullptr) {
      return;
    }

    SDL_DestroyWindow(window_);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
  }

  SDL_Window* Window::window() const noexcept {
    return window_;
  }

  void* Window::nativeHandle() const noexcept {
    return window_;
  }

  app::Extent Window::pixelSize() const noexcept {
    int width = 0;
    int height = 0;

    SDL_GetWindowSizeInPixels(window_, &width, &height);

    return {static_cast<uint32_t>(std::max(width, 0)), static_cast<uint32_t>(std::max(height, 0))};
  }

  app::Extent Window::logicalSize() const noexcept {
    return logicalSize_;
  }

  void Window::setLogicalSize(app::Extent size) {
    logicalSize_ = size;
  }

  EventFilterId Window::addEventFilter(EventFilter filter, void* userData) {
    OLY_ASSERT(!offering_, "Window::addEventFilter called from inside a filter, type=Window");

    const EventFilterId id = nextId_++;

    filters_.push_back({id, filter, userData});

    return id;
  }

  void Window::removeEventFilter(EventFilterId filter) {
    OLY_ASSERT(!offering_, "Window::removeEventFilter id={} called from inside a filter, type=Window", filter);

    const auto found = std::find_if(filters_.begin(), filters_.end(), [filter](const Registration& registration) { return registration.id == filter; });

    OLY_ASSERT(found != filters_.end(), "Window::removeEventFilter id={} is not registered, type=Window", filter);

    if (found != filters_.end()) {
      filters_.erase(found);
    }
  }

  bool Window::offer(const SDL_Event& event) {
    offering_ = true;

    bool consumed = false;

    for (const Registration& registration : filters_) {
      consumed = registration.filter(registration.userData, event) || consumed;
    }

    offering_ = false;

    return consumed && withholdable(event);
  }

  Window& installWindow(app::Engine& engine, Window window) {
    Window& installed = engine.insertFrameResource(std::move(window));

    engine.provideFrameService<app::HostWindow, BorrowedWindow>("sdl", [&installed](app::Engine&) -> std::unique_ptr<BorrowedWindow> {
      return std::make_unique<BorrowedWindow>(installed);
    });

    return installed;
  }

}
