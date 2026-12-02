#include <SDL3/SDL.h>
#include <doctest/doctest.h>

#include <cstddef>
#include <cstring>
#include <filesystem>
#include <optional>

#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/core/identity.hpp"
#include "oly/core/reflection.hpp"
#include "oly/ecs/entity.hpp"
#include "oly/ecs/world.hpp"
#include "oly/input/physical_button.hpp"
#include "oly/inspector/plugin.hpp"
#include "oly/inspector_imgui/plugin.hpp"
#include "oly/native_host/run.hpp"
#include "oly/native_host/surface.hpp"
#include "oly/native_host/window.hpp"

using oly::app::Engine;
using oly::input::ButtonAction;
using oly::input::MouseButton;
using oly::native_host::run;
using oly::native_host::Surface;
using oly::native_host::Window;

namespace tests {
  enum class Mood : uint8_t { calm,
                              angry };

  struct Gauges {
    float f32;
    double f64;
    int8_t i8;
    uint8_t u8;
    int16_t i16;
    uint16_t u16;
    int32_t i32;
    uint32_t u32;
    int64_t i64;
    uint64_t u64;
    Mood mood;
    oly::ecs::Entity owner;
  };
}

namespace oly::core {
  template <>
  struct Identity<tests::Mood> {
    static constexpr std::string_view qualifiedName = "tests::Mood";
  };

  template <>
  struct Identity<tests::Gauges> {
    static constexpr std::string_view qualifiedName = "tests::Gauges";
  };
}

namespace {
  constexpr int WindowWidth = 800;
  constexpr int WindowHeight = 400;
  constexpr int LogicalSize = 400;
  constexpr float InsidePanelX = 300.0f;
  constexpr float InsidePanelY = 20.0f;
  constexpr float BesidePanelX = 550.0f;
  constexpr float BesidePanelY = 350.0f;

  struct Pixels {
    SDL_Color insidePanel{};
    SDL_Color belowPanel{};
  };

  struct CapturePhase {};

  void readPixels(oly::app::Res<const Surface> surface, oly::app::Res<Pixels> pixels) {
    SDL_Renderer* renderer = surface->renderer();
    int width = 0;
    int height = 0;
    SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;
    SDL_GetRenderLogicalPresentation(renderer, &width, &height, &mode);
    SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);

    const auto read = [renderer](int x, int y) {
      const SDL_Rect area{x, y, 1, 1};
      SDL_Surface* image = SDL_RenderReadPixels(renderer, &area);
      SDL_Color color{};
      REQUIRE(image != nullptr);
      SDL_ReadSurfacePixel(image, 0, 0, &color.r, &color.g, &color.b, &color.a);
      SDL_DestroySurface(image);

      return color;
    };

    pixels->insidePanel = read(20, 20);
    pixels->belowPanel = read(20, 350);
    SDL_SetRenderLogicalPresentation(renderer, width, height, mode);
  }

  struct Session {
    Window window{{"overlay", WindowWidth, WindowHeight}};
    oly::ecs::World world;
    Surface& surface = world.insertResource(Surface(window.window(), window.renderer()));
    std::optional<Engine> holder;
    ButtonAction fire;

    Session() {
      SDL_SetRenderLogicalPresentation(window.renderer(), LogicalSize, LogicalSize, SDL_LOGICAL_PRESENTATION_LETTERBOX);
      holder.emplace(world);
      fire = engine().actions().declareButton("fire");
      engine().actions().bind(fire, MouseButton::Left);
      engine().installPlugin<oly::inspector::Plugin>();
      engine().installPlugin<oly::inspector_imgui::Plugin>();
    }

    Engine& engine() {
      return *holder;
    }

    SDL_Event mouseEvent(SDL_EventType type, float x, float y) {
      SDL_Event event{};
      event.type = type;

      if (type == SDL_EVENT_MOUSE_MOTION) {
        event.motion.windowID = SDL_GetWindowID(window.window());
        event.motion.x = x;
        event.motion.y = y;
      } else {
        event.button.windowID = SDL_GetWindowID(window.window());
        event.button.button = SDL_BUTTON_LEFT;
        event.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.button.x = x;
        event.button.y = y;
      }

      return event;
    }

    void push(SDL_EventType type, float x, float y) {
      SDL_Event event = mouseEvent(type, x, y);
      REQUIRE(SDL_PushEvent(&event));
    }

    void click(float x, float y) {
      push(SDL_EVENT_MOUSE_MOTION, x, y);
      push(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y);
    }

    void release(float x, float y) {
      push(SDL_EVENT_MOUSE_BUTTON_UP, x, y);
    }

    void frames(uint64_t count) {
      run(engine(), window, {.maxFrames = count});
    }

    bool held() {
      engine().actions().capture();

      return engine().actions().button(fire).held;
    }
  };
}

TEST_CASE("a click on the panel does not reach the action map, a click beside it does") {
  Session session;
  session.frames(3);

  session.click(InsidePanelX, InsidePanelY);
  session.frames(2);
  const bool heldAfterPanelClick = session.held();
  session.release(InsidePanelX, InsidePanelY);
  session.frames(2);

  session.click(BesidePanelX, BesidePanelY);
  session.frames(2);

  CHECK_FALSE(heldAfterPanelClick);
  CHECK(session.held());
}

TEST_CASE("a press outside released over the panel leaves nothing held") {
  Session session;
  session.frames(3);

  session.click(BesidePanelX, BesidePanelY);
  session.push(SDL_EVENT_MOUSE_MOTION, InsidePanelX, InsidePanelY);
  session.release(InsidePanelX, InsidePanelY);
  session.frames(2);
  const bool heldAfterRelease = session.held();
  session.click(BesidePanelX, BesidePanelY);
  session.frames(2);

  CHECK_FALSE(heldAfterRelease);
  CHECK(session.held());
}

TEST_CASE("the panel draws in window pixels") {
  Session session;
  Pixels& pixels = session.world.insertResource(Pixels{});
  session.engine().addPhase<CapturePhase>(oly::app::Frame{}).after<oly::inspector_imgui::Overlay>();
  session.engine().addSystem<&readPixels>(CapturePhase{}, "readPixels");

  session.frames(3);

  CHECK((pixels.insidePanel.r != 0 || pixels.insidePanel.g != 0 || pixels.insidePanel.b != 0));
  CHECK(pixels.belowPanel.r == 0);
  CHECK(pixels.belowPanel.g == 0);
  CHECK(pixels.belowPanel.b == 0);
}

TEST_CASE("the game's logical presentation survives the overlay") {
  Session session;

  session.frames(3);

  int width = 0;
  int height = 0;
  SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;
  REQUIRE(SDL_GetRenderLogicalPresentation(session.window.renderer(), &width, &height, &mode));
  CHECK(width == LogicalSize);
  CHECK(height == LogicalSize);
  CHECK(mode == SDL_LOGICAL_PRESENTATION_LETTERBOX);
}

TEST_CASE("no imgui.ini is written") {
  Session session;

  session.frames(3);

  CHECK_FALSE(std::filesystem::exists("imgui.ini"));
}

TEST_CASE("without a Surface the plugin registers nothing") {
  oly::ecs::World world;
  Engine engine{world};
  const size_t resourcesBefore = world.insertedResources().size();

  engine.installPlugin<oly::inspector::Plugin>();
  engine.installPlugin<oly::inspector_imgui::Plugin>();
  engine.setTimingEnabled(true);
  engine.frame(0.0);
  engine.frame(0.1);

  bool drawn = false;

  for (const oly::app::SystemTiming& timing : engine.systemTimings()) {
    drawn = drawn || timing.name == "inspector_imgui.drawOverlay";
  }

  CHECK_FALSE(drawn);
  CHECK(world.insertedResources().size() == resourcesBefore);
}

TEST_CASE("destroying the Engine removes the filter") {
  Session session;
  session.frames(3);

  session.holder.reset();
  SDL_Event event = session.mouseEvent(SDL_EVENT_MOUSE_MOTION, InsidePanelX, InsidePanelY);

  CHECK_FALSE(session.surface.offer(event));
}

TEST_CASE("a resource with a field of every type is drawn without a write") {
  using oly::core::DescriptorKind;
  using oly::core::FieldDescriptor;
  using oly::core::FieldType;
  using oly::core::NoStableId;
  using oly::core::stableIdOf;
  static constexpr std::string_view moodValues[] = {"calm", "angry"};
  static constexpr FieldDescriptor gaugeFields[] = {
    {"f32", FieldType::F32, offsetof(tests::Gauges, f32), 0, NoStableId},
    {"f64", FieldType::F64, offsetof(tests::Gauges, f64), 0, NoStableId},
    {"i8", FieldType::I8, offsetof(tests::Gauges, i8), 0, NoStableId},
    {"u8", FieldType::U8, offsetof(tests::Gauges, u8), 0, NoStableId},
    {"i16", FieldType::I16, offsetof(tests::Gauges, i16), 0, NoStableId},
    {"u16", FieldType::U16, offsetof(tests::Gauges, u16), 0, NoStableId},
    {"i32", FieldType::I32, offsetof(tests::Gauges, i32), 0, NoStableId},
    {"u32", FieldType::U32, offsetof(tests::Gauges, u32), 0, NoStableId},
    {"i64", FieldType::I64, offsetof(tests::Gauges, i64), 0, NoStableId},
    {"u64", FieldType::U64, offsetof(tests::Gauges, u64), 0, NoStableId},
    {"mood", FieldType::Enum, offsetof(tests::Gauges, mood), 0, stableIdOf("tests::Mood")},
    {"owner", FieldType::Entity, offsetof(tests::Gauges, owner), 0, NoStableId},
  };
  static constexpr oly::core::TypeDescriptor table[] = {
    {"tests::Mood", stableIdOf("tests::Mood"), DescriptorKind::Enum, sizeof(tests::Mood), alignof(tests::Mood), false, {}, moodValues},
    {"tests::Gauges", stableIdOf("tests::Gauges"), DescriptorKind::Resource, sizeof(tests::Gauges), alignof(tests::Gauges), true, gaugeFields, {}},
  };
  Session session;
  session.engine().declareReflection(table);
  const tests::Gauges before{1.5f, 2.5, -3, 4, -5, 6, -7, 8, -9, 10, tests::Mood::angry, {1, 2}};
  tests::Gauges& gauges = session.world.insertResource(tests::Gauges(before));

  session.frames(4);

  CHECK(std::memcmp(&gauges, &before, sizeof(before)) == 0);
}
