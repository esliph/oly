#include "oly/native_host/surface.hpp"

#include <SDL3/SDL.h>
#include <doctest/doctest.h>

#include "oly/app/engine.hpp"
#include "oly/ecs/world.hpp"
#include "oly/input/physical_button.hpp"
#include "oly/native_host/run.hpp"
#include "oly/native_host/window.hpp"

using oly::app::Engine;
using oly::input::ButtonAction;
using oly::input::Key;
using oly::native_host::run;
using oly::native_host::RunOptions;
using oly::native_host::Surface;
using oly::native_host::Window;

namespace {
  struct Probe {
    bool consume;
    int calls = 0;
  };

  bool probe(void* userData, const SDL_Event&) {
    Probe& state = *static_cast<Probe*>(userData);
    ++state.calls;

    return state.consume;
  }

  SDL_Event keyEvent(SDL_EventType type, SDL_Scancode scancode, SDL_WindowID windowId = 0) {
    SDL_Event event{};
    event.type = type;
    event.key.windowID = windowId;
    event.key.scancode = scancode;
    event.key.down = type == SDL_EVENT_KEY_DOWN;

    return event;
  }

  SDL_Event plainEvent(SDL_EventType type) {
    SDL_Event event{};
    event.type = type;

    return event;
  }

  struct Session {
    Window window{{"test", 320, 200}};
    oly::ecs::World world;
    Engine engine{world};
    Surface& surface = engine.insertFrameResource(Surface(window.window(), window.renderer()));
    ButtonAction fire = engine.actions().declareButton("fire");

    Session() {
      engine.actions().bind(fire, Key::W);
    }

    void push(SDL_EventType type) {
      SDL_Event event = keyEvent(type, SDL_SCANCODE_W, SDL_GetWindowID(window.window()));
      REQUIRE(SDL_PushEvent(&event));
    }

    void frames(uint64_t count) {
      run(engine, window, {.maxFrames = count});
    }

    bool held() {
      engine.actions().capture();

      return engine.actions().button(fire).held;
    }
  };
}

TEST_CASE("every filter sees every event and consumption is an OR, in both registration orders") {
  Probe counting{false};
  Probe consuming{true};
  Surface surface(nullptr, nullptr);

  SUBCASE("counting first") {
    surface.addEventFilter(&probe, &counting);
    surface.addEventFilter(&probe, &consuming);
  }
  SUBCASE("consuming first") {
    surface.addEventFilter(&probe, &consuming);
    surface.addEventFilter(&probe, &counting);
  }

  const bool consumed = surface.offer(keyEvent(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_W));

  CHECK(consumed);
  CHECK(counting.calls == 1);
  CHECK(consuming.calls == 1);
}

TEST_CASE("a filter that consumes nothing lets the event through") {
  Probe counting{false};
  Surface surface(nullptr, nullptr);
  surface.addEventFilter(&probe, &counting);

  const bool consumed = surface.offer(keyEvent(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_W));

  CHECK_FALSE(consumed);
  CHECK(counting.calls == 1);
}

TEST_CASE("only a key press, a mouse motion and a mouse press are withheld") {
  Probe consuming{true};
  Surface surface(nullptr, nullptr);
  surface.addEventFilter(&probe, &consuming);

  CHECK(surface.offer(plainEvent(SDL_EVENT_KEY_DOWN)));
  CHECK(surface.offer(plainEvent(SDL_EVENT_MOUSE_MOTION)));
  CHECK(surface.offer(plainEvent(SDL_EVENT_MOUSE_BUTTON_DOWN)));
  CHECK(consuming.calls == 3);
}

TEST_CASE("releases, quit, close, focus and visibility events are never withheld") {
  Probe consuming{true};
  Surface surface(nullptr, nullptr);
  surface.addEventFilter(&probe, &consuming);
  const SDL_EventType types[] = {SDL_EVENT_KEY_UP,
                                 SDL_EVENT_MOUSE_BUTTON_UP,
                                 SDL_EVENT_QUIT,
                                 SDL_EVENT_WINDOW_CLOSE_REQUESTED,
                                 SDL_EVENT_WINDOW_FOCUS_LOST,
                                 SDL_EVENT_WINDOW_HIDDEN,
                                 SDL_EVENT_WINDOW_SHOWN,
                                 SDL_EVENT_WINDOW_RESTORED};
  int expectedCalls = 0;

  for (SDL_EventType type : types) {
    CAPTURE(static_cast<int>(type));

    CHECK_FALSE(surface.offer(plainEvent(type)));
    CHECK(consuming.calls == ++expectedCalls);
  }
}

TEST_CASE("a removed filter is not offered events") {
  Probe first{false};
  Probe second{false};
  Surface surface(nullptr, nullptr);
  const oly::native_host::EventFilterId firstId = surface.addEventFilter(&probe, &first);
  surface.addEventFilter(&probe, &second);

  surface.removeEventFilter(firstId);
  surface.offer(keyEvent(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_W));

  CHECK(first.calls == 0);
  CHECK(second.calls == 1);
}

TEST_CASE("run withholds a consumed press from the action map") {
  Session session;
  Probe state{false};
  session.surface.addEventFilter(&probe, &state);

  SUBCASE("a filter that consumes") {
    state.consume = true;
    session.push(SDL_EVENT_KEY_DOWN);
    session.frames(2);

    CHECK_FALSE(session.held());
  }
  SUBCASE("a filter that consumes nothing") {
    session.push(SDL_EVENT_KEY_DOWN);
    session.frames(2);

    CHECK(session.held());
  }
}

TEST_CASE("a release after a delivered press reaches the action map while a filter consumes") {
  Session session;
  session.push(SDL_EVENT_KEY_DOWN);
  session.frames(2);
  REQUIRE(session.held());
  Probe consuming{true};
  session.surface.addEventFilter(&probe, &consuming);

  session.push(SDL_EVENT_KEY_UP);
  session.frames(2);

  CHECK_FALSE(session.held());
}
