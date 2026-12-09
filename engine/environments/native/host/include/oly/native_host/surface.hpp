#pragma once

#include <cstdint>
#include <vector>

struct SDL_Window;
struct SDL_Renderer;
union SDL_Event;

namespace oly::native_host {
  // Returns true when it consumed the event. Called with every event, whatever the other filters answered.
  using EventFilter = bool (*)(void* userData, const SDL_Event& event);
  using EventFilterId = uint32_t;

  // A frame resource that runGame inserts before setUpGame, so a plugin finds it at install: render systems take it as
  // FrameRes<const Surface>. It does not own the window.
  class Surface {
   private:
    struct Registration {
      EventFilterId id;
      EventFilter filter;
      void* userData;
    };

    SDL_Window* window_;
    SDL_Renderer* renderer_;
    std::vector<Registration> filters_;
    EventFilterId nextId_ = 1;
    bool offering_ = false;

   public:
    Surface(SDL_Window* window, SDL_Renderer* renderer) noexcept;

    SDL_Window* window() const noexcept;
    SDL_Renderer* renderer() const noexcept;

    // Filters run in registration order. OLY_ASSERT when called from inside a filter.
    EventFilterId addEventFilter(EventFilter filter, void* userData);
    // OLY_ASSERT when called from inside a filter or with an id that is not registered.
    void removeEventFilter(EventFilterId filter);

    // True when a filter consumed the event and the event may be withheld from the action map. Only a key press, a mouse
    // motion and a mouse press may be: a release, a quit, a close, a focus change and a visibility change always pass, so
    // an action cannot stay held because its release was consumed.
    bool offer(const SDL_Event& event);
  };
}
