#include <SDL3/SDL.h>
#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <cstddef>
#include <cstring>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../src/frontend.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/assets/handle.hpp"
#include "oly/assets/loader.hpp"
#include "oly/assets/memory_source.hpp"
#include "oly/assets/server.hpp"
#include "oly/assets/source.hpp"
#include "oly/core/identity.hpp"
#include "oly/core/reflection.hpp"
#include "oly/ecs/entity.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/input/physical_button.hpp"
#include "oly/inspector/plugin.hpp"
#include "oly/inspector_imgui/plugin.hpp"
#include "oly/native_host/run.hpp"
#include "oly/native_host/window.hpp"
#include "oly/profiler/plugin.hpp"
#include "oly/render2d/plugin.hpp"
#include "target_capture.hpp"

using oly::app::Engine;
using oly::core::DescriptorKind;
using oly::core::FieldDescriptor;
using oly::core::FieldType;
using oly::core::NoStableId;
using oly::core::stableIdOf;
using oly::input::ButtonAction;
using oly::input::MouseButton;
using oly::native_host::installWindow;
using oly::native_host::run;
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

  struct Marker {
    int value;
  };

  struct Text {};

  struct Shelf {
    oly::assets::Handle<Text> image;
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

  template <>
  struct Identity<tests::Text> {
    static constexpr std::string_view qualifiedName = "tests::Text";
  };

  template <>
  struct Identity<tests::Shelf> {
    static constexpr std::string_view qualifiedName = "tests::Shelf";
  };

}

namespace {

  constexpr int WindowWidth = 800;
  constexpr int WindowHeight = 400;
  constexpr int LogicalSize = 400;
  constexpr float InsidePanelX = 300.0f;
  constexpr float InsidePanelY = 20.0f;
  constexpr float InsideProfilerX = 500.0f;
  constexpr float InsideProfilerY = 60.0f;
  constexpr float BesidePanelX = 550.0f;
  constexpr float BesidePanelY = 350.0f;
  // Two pixels right of the 420-pixel panel: ImGui grabs its resize border there.
  constexpr float ResizeBorderX = 422.0f;
  constexpr float ResizeBorderY = 150.0f;

  constexpr std::string_view MoodValues[] = {"calm", "angry"};
  constexpr FieldDescriptor GaugeFields[] = {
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
  constexpr oly::core::TypeDescriptor GaugeTable[] = {
    {"tests::Mood", stableIdOf("tests::Mood"), DescriptorKind::Enum, sizeof(tests::Mood), alignof(tests::Mood), false, {}, MoodValues},
    {"tests::Gauges", stableIdOf("tests::Gauges"), DescriptorKind::Resource, sizeof(tests::Gauges), alignof(tests::Gauges), true, GaugeFields, {}},
  };

  constexpr FieldDescriptor ShelfFields[] = {
    {"image", FieldType::Handle, offsetof(tests::Shelf, image), 0, stableIdOf("tests::Text")},
  };
  constexpr oly::core::TypeDescriptor ShelfTable[] = {
    {"tests::Text", stableIdOf("tests::Text"), DescriptorKind::Asset, 0, 1, false, {}, {}},
    {"tests::Shelf", stableIdOf("tests::Shelf"), DescriptorKind::Resource, sizeof(tests::Shelf), alignof(tests::Shelf), false, ShelfFields, {}},
  };

  std::expected<void, std::string> loadText(oly::assets::LoadContext&, tests::Text&) {
    return {};
  }

  // The text the panel drew in the last frame, read through ImGui's log, which also draws the items a scroll hides.
  struct PanelText {
    std::string lastFrame;
  };

  void startPanelLog(ImGuiContext*, ImGuiContextHook*) {
    ImGui::LogToBuffer(0);
  }

  void keepPanelLog(ImGuiContext* context, ImGuiContextHook* hook) {
    static_cast<PanelText*>(hook->UserData)->lastFrame = context->LogBuffer.c_str();
    ImGui::LogFinish();
  }

  ImGuiID panelWindowId() {
    return ImGui::FindWindowByName("Inspector")->ID;
  }

  ImGuiID profilerWindowId() {
    return ImGui::FindWindowByName("Profiler")->ID;
  }

  ImGuiID scopedId(ImGuiID scope, const std::string& label) {
    return ImGui::GetIDWithSeed(label.c_str(), nullptr, scope);
  }

  ImGuiID scopedId(ImGuiID scope, int index) {
    return ImGui::GetIDWithSeed(index, scope);
  }

  // Presses the widget in the next frame, as Enter on it would; a text field takes the keyboard.
  void activate(ImGuiID id) {
    ImGui::ActivateItemByID(id);
    ImGui::GetCurrentContext()->NavNextActivateFlags = ImGuiActivateFlags_PreferInput;
  }

  struct Session {
    oly::ecs::World world;
    std::optional<Engine> holder;
    ButtonAction fire;
    PanelText* pendingText = nullptr;

    explicit Session(oly::profiler::Config profilerConfig = {}) {
      startEngine();
      fire = engine().actions().declareButton("fire");
      engine().actions().bind(fire, MouseButton::Left);
      engine().installPlugin<oly::inspector::Plugin>();
      engine().installPlugin<oly::profiler::Plugin>(profilerConfig);
      engine().installPlugin<oly::inspector_imgui::Plugin>();
    }

    oly::profiler::Plugin& profiler() {
      return engine().plugin<oly::profiler::Plugin>();
    }

    // The Window belongs to its Engine, as runGame makes it.
    void startEngine() {
      holder.emplace(world);
      installWindow(*holder, Window({"overlay", WindowWidth, WindowHeight})).setLogicalSize({LogicalSize, LogicalSize});
      holder->installPlugin<oly::render2d::Plugin>();
    }

    Engine& engine() {
      return *holder;
    }

    Window& window() {
      return engine().frameResource<Window>();
    }

    SDL_Event mouseEvent(SDL_EventType type, float x, float y) {
      SDL_Event event{};
      event.type = type;

      if (type == SDL_EVENT_MOUSE_MOTION) {
        event.motion.windowID = SDL_GetWindowID(window().window());
        event.motion.x = x;
        event.motion.y = y;
      } else {
        event.button.windowID = SDL_GetWindowID(window().window());
        event.button.button = SDL_BUTTON_LEFT;
        event.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.button.x = x;
        event.button.y = y;
      }

      return event;
    }

    SDL_Event keyEvent(SDL_EventType type, SDL_Keycode key, SDL_Scancode scancode) {
      SDL_Event event{};
      event.type = type;
      event.key.windowID = SDL_GetWindowID(window().window());
      event.key.key = key;
      event.key.scancode = scancode;
      event.key.down = type == SDL_EVENT_KEY_DOWN;

      return event;
    }

    SDL_Event windowEvent(SDL_EventType type) {
      SDL_Event event{};
      event.type = type;
      event.window.windowID = SDL_GetWindowID(window().window());

      return event;
    }

    void type(const char* text) {
      SDL_Event event{};
      event.type = SDL_EVENT_TEXT_INPUT;
      event.text.windowID = SDL_GetWindowID(window().window());
      event.text.text = text;

      window().offer(event);
    }

    void pressEnter() {
      window().offer(keyEvent(SDL_EVENT_KEY_DOWN, SDLK_RETURN, SDL_SCANCODE_RETURN));
      frames(1);
      window().offer(keyEvent(SDL_EVENT_KEY_UP, SDLK_RETURN, SDL_SCANCODE_RETURN));
    }

    // The panel builds on the first frame, so its context exists only after that frame: the hooks go in then.
    void recordText(PanelText& text) {
      pendingText = &text;
    }

    void hookText(PanelText& text) {
      ImGuiContextHook start;
      start.Type = ImGuiContextHookType_NewFramePost;
      start.Callback = &startPanelLog;

      ImGui::AddContextHook(ImGui::GetCurrentContext(), &start);

      ImGuiContextHook keep;
      keep.Type = ImGuiContextHookType_EndFramePre;
      keep.Callback = &keepPanelLog;
      keep.UserData = &text;

      ImGui::AddContextHook(ImGui::GetCurrentContext(), &keep);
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
      if (pendingText != nullptr && count > 0) {
        run(engine(), window(), {.maxFrames = 1});
        hookText(*std::exchange(pendingText, nullptr));
        --count;
      }

      run(engine(), window(), {.maxFrames = count});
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

  render2d_testing::addTargetCapture<oly::inspector_imgui::Overlay>(session.engine());

  session.frames(3);

  CHECK(render2d_testing::capturedPixel(session.engine(), 20, 20) != render2d_testing::Rgba{0, 0, 0, 255});
  CHECK(render2d_testing::capturedPixel(session.engine(), 20, 350) == render2d_testing::Rgba{0, 0, 0, 255});
}

TEST_CASE("no imgui.ini is written") {
  std::filesystem::remove("imgui.ini");

  std::optional<Session> session(std::in_place);

  session->frames(3);

  session.reset();

  CHECK_FALSE(std::filesystem::exists("imgui.ini"));
}

TEST_CASE("without a Window the plugin registers nothing") {
  oly::ecs::World world;
  Engine engine{world};

  engine.installPlugin<oly::inspector::Plugin>();
  engine.installPlugin<oly::profiler::Plugin>();
  engine.installPlugin<oly::inspector_imgui::Plugin>();
  engine.setTimingEnabled(true);
  engine.frame(0.0);
  engine.frame(0.1);

  bool drawn = false;

  for (const oly::app::SystemTiming& timing : engine.systemTimings()) {
    drawn = drawn || timing.name == "inspector_imgui.drawOverlay";
  }

  CHECK_FALSE(drawn);
  CHECK(engine.tryFrameResource<oly::inspector_imgui::detail::FrontendHandle>() == nullptr);
  CHECK_FALSE(engine.plugin<oly::profiler::Plugin>().started());
}

TEST_CASE("the profiler and render2d run in one engine") {
  oly::ecs::World world;
  Engine engine{world};

  engine.installPlugin<oly::essentials2d::Plugin>();
  engine.installPlugin<oly::render2d::Plugin>();
  engine.installPlugin<oly::profiler::Plugin>().start();

  engine.frame(0.0);
  engine.frame(0.1);

  CHECK(engine.plugin<oly::profiler::Plugin>().frameCount() == 1);
}

TEST_CASE("destroying the Engine takes the filter down with its Window") {
  Session session;

  session.frames(3);

  CHECK_NOTHROW(session.holder.reset());
  CHECK_FALSE(session.holder.has_value());
}

TEST_CASE("a second Engine on the same World draws the panel and takes its clicks") {
  Session session;

  session.frames(3);
  session.holder.reset();

  session.startEngine();
  session.engine().installPlugin<oly::inspector::Plugin>();
  session.engine().installPlugin<oly::profiler::Plugin>();
  session.engine().installPlugin<oly::inspector_imgui::Plugin>();
  session.frames(3);

  const SDL_Event event = session.mouseEvent(SDL_EVENT_MOUSE_MOTION, InsidePanelX, InsidePanelY);

  CHECK(session.window().offer(event));
}

TEST_CASE("the panel leaves the SDL mouse hints and the cursor as the game set them") {
  REQUIRE(SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "0"));
  REQUIRE(SDL_SetHint(SDL_HINT_MOUSE_AUTO_CAPTURE, "1"));

  Session session;

  REQUIRE(SDL_HideCursor());

  session.frames(3);

  CHECK(std::string_view(SDL_GetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH)) == "0");
  CHECK(std::string_view(SDL_GetHint(SDL_HINT_MOUSE_AUTO_CAPTURE)) == "1");
  CHECK_FALSE(SDL_CursorVisible());
}

TEST_CASE("a resource with a field of every type is drawn without a write") {
  Session session;

  session.engine().declareReflection(GaugeTable);

  const tests::Gauges before{1.5f, 2.5, -3, 4, -5, 6, -7, 8, -9, 10, tests::Mood::angry, {1, 2}};
  tests::Gauges& gauges = session.world.insertResource(tests::Gauges(before));

  session.frames(4);

  CHECK(std::memcmp(&gauges, &before, sizeof(before)) == 0);
}

TEST_CASE("losing the focus during a press on the panel lets the next motion reach the game") {
  Session session;

  session.frames(3);

  REQUIRE(session.window().offer(session.mouseEvent(SDL_EVENT_MOUSE_BUTTON_DOWN, InsidePanelX, InsidePanelY)));

  session.window().offer(session.windowEvent(SDL_EVENT_WINDOW_FOCUS_LOST));

  CHECK_FALSE(session.window().offer(session.mouseEvent(SDL_EVENT_MOUSE_MOTION, BesidePanelX, BesidePanelY)));
}

TEST_CASE("a press on the resize border just outside the panel does not reach the action map") {
  Session session;

  session.frames(3);

  session.click(ResizeBorderX, ResizeBorderY);
  session.frames(2);

  CHECK_FALSE(session.held());
}

TEST_CASE("an entity typed in the field that is not alive is reported next to it") {
  Session session;
  PanelText text;

  session.recordText(text);
  session.frames(3);

  activate(scopedId(panelWindowId(), "entity"));
  session.frames(1);
  session.type("7:3");
  session.frames(1);
  session.pressEnter();
  session.frames(1);

  CHECK(text.lastFrame.contains("not alive"));
}

TEST_CASE("a page past the rows left after entities die starts again at the first row") {
  Session session;
  PanelText text;

  session.recordText(text);

  std::vector<oly::ecs::Entity> markers;

  for (int index = 0; index < 120; ++index) {
    markers.push_back(session.world.spawn(tests::Marker{index}));
  }

  session.frames(3);

  const oly::inspector::Listing listing = session.engine().plugin<oly::inspector::Plugin>().list();

  int markerArchetype = 0;

  while (listing.archetypes[static_cast<size_t>(markerArchetype)].rowCount != 120) {
    ++markerArchetype;
  }

  const std::string markerLabel = std::string(listing.archetypes[static_cast<size_t>(markerArchetype)].components.front()) + "  (120)";
  const ImGuiID window = panelWindowId();

  activate(scopedId(scopedId(scopedId(window, "Archetypes"), markerArchetype), markerLabel));
  session.frames(2);
  activate(scopedId(window, ">"));
  session.frames(2);
  activate(scopedId(window, ">"));
  session.frames(2);

  for (size_t index = 0; index < 80; ++index) {
    session.world.destroy(markers[index]);
  }

  activate(scopedId(window, "Refresh"));
  session.frames(2);

  CHECK(text.lastFrame.contains("rows 0..40 of 40"));
}

TEST_CASE("a selected archetype stays selected when another one is removed and the list shifts") {
  Session session;
  PanelText text;

  session.recordText(text);

  const oly::ecs::Entity before = session.world.spawn(tests::Gauges{});

  for (int index = 0; index < 120; ++index) {
    session.world.spawn(tests::Marker{index});
  }

  session.frames(3);

  const oly::inspector::Listing listing = session.engine().plugin<oly::inspector::Plugin>().list();

  int markerArchetype = 0;

  while (listing.archetypes[static_cast<size_t>(markerArchetype)].rowCount != 120) {
    ++markerArchetype;
  }

  const std::string markerLabel = std::string(listing.archetypes[static_cast<size_t>(markerArchetype)].components.front()) + "  (120)";
  const ImGuiID window = panelWindowId();

  activate(scopedId(scopedId(scopedId(window, "Archetypes"), markerArchetype), markerLabel));
  session.frames(2);

  CHECK(text.lastFrame.contains("of 120"));

  session.world.destroy(before);
  session.world.collectArchetypes(1);
  session.world.collectArchetypes(1);
  activate(scopedId(window, "Refresh"));
  session.frames(2);

  CHECK(text.lastFrame.contains("of 120"));
}

TEST_CASE("a key press reaches the game unless a field of the panel has the keyboard") {
  Session session;

  session.frames(3);

  const SDL_Event press = session.keyEvent(SDL_EVENT_KEY_DOWN, SDLK_W, SDL_SCANCODE_W);
  const bool takenWithoutField = session.window().offer(press);

  session.window().offer(session.keyEvent(SDL_EVENT_KEY_UP, SDLK_W, SDL_SCANCODE_W));
  activate(scopedId(panelWindowId(), "entity"));
  session.frames(2);

  const bool takenByField = session.window().offer(press);

  CHECK_FALSE(takenWithoutField);
  CHECK(takenByField);
}

TEST_CASE("a press beside the panel does not reach the action map while a popup of the panel is open") {
  Session session;

  session.engine().declareReflection(GaugeTable);
  session.world.insertResource(tests::Gauges{});
  session.frames(3);

  const ImGuiID gauges = scopedId(scopedId(panelWindowId(), "Resources"), "tests::Gauges");

  activate(scopedId(scopedId(gauges, "tests::Gauges.mood"), "mood"));
  session.frames(2);

  session.click(BesidePanelX, BesidePanelY);
  session.frames(2);

  CHECK_FALSE(session.held());
}

TEST_CASE("a handle field is drawn as its path and state, with no input widget") {
  Session session;
  PanelText text;

  session.recordText(text);
  session.engine().declareReflection(ShelfTable);

  auto source = std::make_unique<oly::assets::MemorySource>();

  source->write("a.txt", {});

  session.engine().provideService<oly::assets::AssetSource>("memory", std::move(source));
  session.engine().chooseService<oly::assets::AssetSource>("memory");
  session.engine().assets().registerLoader<tests::Text>(".txt", loadText);

  const oly::assets::Handle<tests::Text> image = session.engine().assets().load<tests::Text>("a.txt");

  session.engine().assets().waitForLoads();

  const tests::Shelf& shelf = session.world.insertResource(tests::Shelf{image});

  session.frames(3);

  const ImGuiID resources = scopedId(scopedId(panelWindowId(), "Resources"), "tests::Shelf");
  const ImGuiID imageField = scopedId(scopedId(resources, "tests::Shelf.image"), "image");

  activate(imageField);
  session.frames(2);

  CHECK(text.lastFrame.contains("image: a.txt (Loaded)"));
  CHECK(ImGui::GetActiveID() != imageField);
  CHECK(shelf.image == image);
}

TEST_CASE("with a Window the profiler records and the Profiler window is drawn") {
  Session session;

  session.frames(5);

  CHECK(session.profiler().started());
  CHECK(session.profiler().frameCount() > 0);
  CHECK(ImGui::FindWindowByName("Profiler") != nullptr);
}

TEST_CASE("a game that configures the profiler keeps its frames") {
  Session session({.frames = 7});

  session.frames(20);

  CHECK(session.profiler().frameCount() == 7);
}

TEST_CASE("a game that started the profiler before the overlay keeps its frames") {
  oly::ecs::World world;
  Engine engine{world};

  installWindow(engine, Window({"overlay", WindowWidth, WindowHeight})).setLogicalSize({LogicalSize, LogicalSize});
  engine.installPlugin<oly::render2d::Plugin>();
  engine.installPlugin<oly::inspector::Plugin>();
  engine.installPlugin<oly::profiler::Plugin>({.frames = 7}).start();
  engine.installPlugin<oly::inspector_imgui::Plugin>();

  run(engine, engine.frameResource<Window>(), {.maxFrames = 20});

  CHECK(engine.plugin<oly::profiler::Plugin>().frameCount() == 7);
}

TEST_CASE("the Freeze button freezes the profiler and the Resume button resumes it") {
  Session session;

  session.frames(5);

  activate(scopedId(profilerWindowId(), "###freeze"));
  session.frames(2);

  const bool frozen = session.profiler().frozen();

  activate(scopedId(profilerWindowId(), "###freeze"));
  session.frames(2);

  CHECK(frozen);
  CHECK_FALSE(session.profiler().frozen());
}

TEST_CASE("a click on the Profiler window does not reach the action map") {
  Session session;

  session.frames(3);

  session.click(InsideProfilerX, InsideProfilerY);
  session.frames(2);

  CHECK_FALSE(session.held());
}

TEST_CASE("Write trace writes a file next to the executable") {
  Session session;

  session.frames(5);
  session.profiler().setFrozen(true);
  session.frames(2);

  const oly::profiler::Plugin& profiler = session.profiler();
  const std::filesystem::path file = std::filesystem::path(SDL_GetBasePath()) / ("trace-" + std::to_string(profiler.frame(profiler.frameCount() - 1).number) + ".json");

  std::filesystem::remove(file);

  activate(scopedId(profilerWindowId(), "###writeTrace"));
  session.frames(2);

  CHECK(std::filesystem::exists(file));

  std::filesystem::remove(file);
}
