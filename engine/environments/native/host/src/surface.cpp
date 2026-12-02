#include "oly/native_host/surface.hpp"

#include <SDL3/SDL.h>

#include <algorithm>

#include "oly/core/assert.hpp"

namespace oly::native_host {
  namespace {
    bool withholdable(const SDL_Event& event) {
      return event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_MOUSE_MOTION || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    }
  }

  Surface::Surface(SDL_Window* window, SDL_Renderer* renderer) noexcept
    : window_(window),
      renderer_(renderer) {}

  SDL_Window* Surface::window() const noexcept {
    return window_;
  }

  SDL_Renderer* Surface::renderer() const noexcept {
    return renderer_;
  }

  EventFilterId Surface::addEventFilter(EventFilter filter, void* userData) {
    OLY_ASSERT(!offering_, "Surface::addEventFilter called from inside a filter, type=Surface");

    const EventFilterId id = nextId_++;
    filters_.push_back({id, filter, userData});

    return id;
  }

  void Surface::removeEventFilter(EventFilterId filter) {
    OLY_ASSERT(!offering_, "Surface::removeEventFilter id=%u called from inside a filter, type=Surface", filter);

    const auto found = std::find_if(filters_.begin(), filters_.end(), [filter](const Registration& registration) { return registration.id == filter; });
    OLY_ASSERT(found != filters_.end(), "Surface::removeEventFilter id=%u is not registered, type=Surface", filter);

    if (found != filters_.end()) {
      filters_.erase(found);
    }
  }

  bool Surface::offer(const SDL_Event& event) {
    offering_ = true;
    bool consumed = false;

    for (const Registration& registration : filters_) {
      consumed = registration.filter(registration.userData, event) || consumed;
    }

    offering_ = false;

    return consumed && withholdable(event);
  }
}
