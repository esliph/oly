// Each case violates a native_host contract and must trigger OLY_ASSERT with the required substrings; only compiled with
// asserts enabled. Same protocol as the app contract_death.
#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "oly/core/assert.hpp"
#include "oly/native_host/surface.hpp"

namespace {
  using oly::native_host::EventFilterId;
  using oly::native_host::Surface;

  const std::vector<const char*>* g_required = nullptr;

  void handler(const char* message) noexcept {
    std::fprintf(stderr, "%s\n", message);

    if (g_required) {
      for (const char* needle : *g_required) {
        if (!std::strstr(message, needle)) {
          std::fprintf(stderr, "message missing the required substring: \"%s\"\n", needle);
          std::fflush(stderr);
          std::_Exit(2);
        }
      }
    }

    std::fflush(stderr);
    std::_Exit(0);
  }

  bool consumeNothing(void*, const SDL_Event&) {
    return false;
  }

  bool addFilter(void* userData, const SDL_Event&) {
    static_cast<Surface*>(userData)->addEventFilter(&consumeNothing, nullptr);

    return false;
  }

  struct Removal {
    Surface* surface;
    EventFilterId filter;
  };

  bool removeFilter(void* userData, const SDL_Event&) {
    const Removal& removal = *static_cast<Removal*>(userData);
    removal.surface->removeEventFilter(removal.filter);

    return false;
  }

  SDL_Event keyPress() {
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;

    return event;
  }

  void addFilterInsideFilter() {
    Surface surface(nullptr, nullptr);
    surface.addEventFilter(&addFilter, &surface);

    surface.offer(keyPress());
  }

  void removeFilterInsideFilter() {
    Surface surface(nullptr, nullptr);
    Removal removal{&surface, surface.addEventFilter(&consumeNothing, nullptr)};
    surface.addEventFilter(&removeFilter, &removal);

    surface.offer(keyPress());
  }

  void removeUnknownFilter() {
    Surface surface(nullptr, nullptr);
    surface.addEventFilter(&consumeNothing, nullptr);

    surface.removeEventFilter(42);
  }

  struct Case {
    const char* name;
    void (*run)();
    std::vector<const char*> required;
  };
}

int main(int argumentCount, char** arguments) {
  static const std::vector<Case> cases = {
    {"add_filter_inside_filter", addFilterInsideFilter, {"Surface::addEventFilter", "from inside a filter"}},
    {"remove_filter_inside_filter", removeFilterInsideFilter, {"Surface::removeEventFilter", "id=1", "from inside a filter"}},
    {"remove_unknown_filter", removeUnknownFilter, {"Surface::removeEventFilter", "id=42", "is not registered"}},
  };

  if (argumentCount != 2) {
    std::fprintf(stderr, "usage: native_host_contract_death <case>\n");
    return 64;
  }

  for (const Case& testCase : cases) {
    if (std::strcmp(testCase.name, arguments[1]) != 0) {
      continue;
    }

    g_required = &testCase.required;
    oly::core::setAssertHandler(&handler);
    testCase.run();
    std::fprintf(stderr, "assert did not fire\n");
    return 1;
  }

  std::fprintf(stderr, "unknown case: %s\n", arguments[1]);
  return 64;
}
