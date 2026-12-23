#include "oly/sdl_renderer/device.hpp"

#include <SDL3/SDL.h>
#include <doctest/doctest.h>

#include <array>
#include <memory>
#include <stdexcept>
#include <vector>

#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/host_devices.hpp"
#include "oly/sdl_renderer/plugin.hpp"

using oly::app::DisplaySettings;
using oly::app::Engine;
using oly::app::Extent;
using oly::app::FrameImage;
using oly::app::FrameReceiver;
using oly::app::FrameRes;
using oly::app::GpuDevice;
using oly::app::HostWindow;
using oly::app::Render;

namespace {

  class TestWindow final : public HostWindow {
   private:
    SDL_Window* window_;
    Extent logicalSize_;
    bool reportsNoPixels_ = false;

   public:
    explicit TestWindow(Extent logicalSize)
      : window_(nullptr),
        logicalSize_(logicalSize) {
      if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        throw std::runtime_error(SDL_GetError());
      }

      window_ = SDL_CreateWindow("test", 320, 200, 0);

      if (window_ == nullptr) {
        throw std::runtime_error(SDL_GetError());
      }
    }

    ~TestWindow() override {
      SDL_DestroyWindow(window_);
      SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }

    void* nativeHandle() const noexcept override {
      return window_;
    }

    void resize(int width, int height) {
      SDL_SetWindowSize(window_, width, height);
      SDL_SyncWindow(window_);
    }

    void reportNoPixels() noexcept {
      reportsNoPixels_ = true;
    }

    Extent pixelSize() const noexcept override {
      if (reportsNoPixels_) {
        return {0, 0};
      }

      int width = 0;
      int height = 0;

      SDL_GetWindowSizeInPixels(window_, &width, &height);

      return {static_cast<uint32_t>(width), static_cast<uint32_t>(height)};
    }

    Extent logicalSize() const noexcept override {
      return logicalSize_;
    }

    void setLogicalSize(Extent size) override {
      logicalSize_ = size;
    }
  };

  struct Opened {
    TestWindow* window = nullptr;
  };

  void provideWindow(Engine& engine, Opened& opened, Extent logicalSize) {
    engine.provideFrameService<HostWindow, TestWindow>("test", [&opened, logicalSize](Engine&) {
      auto window = std::make_unique<TestWindow>(logicalSize);
      opened.window = window.get();

      return window;
    });
  }

  struct Seen {
    bool rendererReached = false;
  };

  void drawWithDevice(FrameRes<oly::sdl_renderer::Device> device, FrameRes<Seen> seen) {
    seen->rendererReached = device->renderer() != nullptr;
  }

  struct Presentation {
    int width = 0;
    int height = 0;
    SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;
  };

  Presentation presentationOf(oly::sdl_renderer::Device& device) {
    Presentation presentation;
    SDL_GetRenderLogicalPresentation(device.renderer(), &presentation.width, &presentation.height, &presentation.mode);

    return presentation;
  }

  using Color = std::array<uint8_t, 3>;

  constexpr Color Black{0, 0, 0};
  constexpr Color Red{255, 0, 0};
  constexpr Color Green{0, 255, 0};
  constexpr Color Blue{0, 0, 255};
  constexpr Color White{255, 255, 255};

  class CopyingReceiver final : public FrameReceiver {
   public:
    int calls = 0;
    bool throws = false;
    std::vector<uint8_t> pixels;
    Extent size{0, 0};
    uint32_t rowBytes = 0;

    void receive(const FrameImage& image) override {
      ++calls;

      if (throws) {
        throw std::runtime_error("receiver failed");
      }

      pixels.assign(image.pixels.begin(), image.pixels.end());
      size = image.size;
      rowBytes = image.rowBytes;
    }

    Color colorAt(uint32_t x, uint32_t y) const {
      const size_t offset = static_cast<size_t>(y) * rowBytes + static_cast<size_t>(x) * 4;

      return {pixels.at(offset), pixels.at(offset + 1), pixels.at(offset + 2)};
    }
  };

  void fill(SDL_Renderer* renderer, const SDL_FRect& area, const Color& color) {
    SDL_SetRenderDrawColor(renderer, color[0], color[1], color[2], 255);
    SDL_RenderFillRect(renderer, &area);
  }

  // Four quadrants of the 160 x 200 logical area, clockwise from the top left.
  void drawQuadrants(FrameRes<oly::sdl_renderer::Device> device) {
    SDL_Renderer* renderer = device->renderer();

    fill(renderer, {0, 0, 80, 100}, Red);
    fill(renderer, {80, 0, 80, 100}, Green);
    fill(renderer, {80, 100, 80, 100}, Blue);
    fill(renderer, {0, 100, 80, 100}, White);
  }

  void checkQuadrants(const CopyingReceiver& receiver) {
    REQUIRE(receiver.size.width == 320);
    REQUIRE(receiver.size.height == 200);
    CHECK(receiver.rowBytes >= 1280);
    CHECK(receiver.colorAt(100, 50) == Red);
    CHECK(receiver.colorAt(220, 50) == Green);
    CHECK(receiver.colorAt(220, 150) == Blue);
    CHECK(receiver.colorAt(100, 150) == White);
    CHECK(receiver.colorAt(79, 50) == Black);
    CHECK(receiver.colorAt(80, 50) == Red);
    CHECK(receiver.colorAt(239, 50) == Green);
    CHECK(receiver.colorAt(240, 50) == Black);
  }

  struct Recorded {
    oly::ecs::World world;
    Opened opened;
    CopyingReceiver receiver;
    Engine engine{world};

    Recorded() {
      provideWindow(engine, opened, {160, 200});
      engine.installPlugin<oly::sdl_renderer::Plugin>();
    }

    GpuDevice& gpu() {
      return *engine.frameService<GpuDevice>();
    }

    SDL_Renderer* renderer() {
      return engine.frameResource<oly::sdl_renderer::Device>().renderer();
    }
  };

  struct LeftBehind {
    SDL_Texture* texture = nullptr;
  };

  constexpr SDL_Rect LeftViewport{10, 20, 50, 60};
  constexpr SDL_Rect LeftClip{1, 2, 3, 4};

  // Draws first, then leaves the state that a careless draw system would leave.
  void leaveStateBehind(FrameRes<oly::sdl_renderer::Device> device, FrameRes<LeftBehind> left) {
    SDL_Renderer* renderer = device->renderer();

    drawQuadrants(device);
    SDL_SetRenderViewport(renderer, &LeftViewport);
    SDL_SetRenderClipRect(renderer, &LeftClip);
    SDL_SetRenderScale(renderer, 3.0f, 3.0f);
    SDL_SetRenderTarget(renderer, left->texture);
  }

}

TEST_CASE("the device presents the window's logical size, letterboxed") {
  oly::ecs::World world;
  Opened opened;
  Engine engine(world);

  provideWindow(engine, opened, {160, 200});
  engine.installPlugin<oly::sdl_renderer::Plugin>();

  engine.frame(0.0);

  auto* device = engine.tryFrameResource<oly::sdl_renderer::Device>();

  REQUIRE(device != nullptr);

  const Presentation presentation = presentationOf(*device);

  CHECK(presentation.width == 160);
  CHECK(presentation.height == 200);
  CHECK(presentation.mode == SDL_LOGICAL_PRESENTATION_LETTERBOX);
}

TEST_CASE("a logical size changed between frames applies at the next frame") {
  oly::ecs::World world;
  Opened opened;
  Engine engine(world);

  provideWindow(engine, opened, {160, 200});
  engine.installPlugin<oly::sdl_renderer::Plugin>();

  engine.frame(0.0);

  opened.window->setLogicalSize({320, 100});
  engine.frame(1.0 / 60);

  const Presentation presentation = presentationOf(*engine.tryFrameResource<oly::sdl_renderer::Device>());

  CHECK(presentation.width == 320);
  CHECK(presentation.height == 100);
}

TEST_CASE("a draw system reaches the device under its own type") {
  oly::ecs::World world;
  Opened opened;
  Engine engine(world);

  Seen& seen = engine.insertFrameResource(Seen{});

  provideWindow(engine, opened, {160, 200});
  engine.installPlugin<oly::sdl_renderer::Plugin>();
  engine.addSystem<&drawWithDevice>(Render{}, "drawWithDevice");

  engine.frame(0.0);

  CHECK(seen.rendererReached);
}

TEST_CASE("vsync turned off applies at the next frame and turns back on") {
  oly::ecs::World world;
  Opened opened;
  Engine engine(world);

  provideWindow(engine, opened, {160, 200});
  engine.installPlugin<oly::sdl_renderer::Plugin>();

  engine.frame(0.0);

  oly::sdl_renderer::Device& device = engine.frameResource<oly::sdl_renderer::Device>();
  const GpuDevice& gpu = *engine.frameService<GpuDevice>();
  const bool vsyncAtOpen = gpu.vsync();

  engine.frameResource<DisplaySettings>().vsync = false;

  const bool vsyncBeforeFrame = gpu.vsync();

  engine.frame(1.0 / 60);

  const bool vsyncWhenOff = gpu.vsync();

  engine.frameResource<DisplaySettings>().vsync = true;
  engine.frame(2.0 / 60);

  int interval = -2;

  REQUIRE(SDL_GetRenderVSync(device.renderer(), &interval));

  CHECK(vsyncAtOpen);
  CHECK(vsyncBeforeFrame);
  CHECK_FALSE(vsyncWhenOff);
  CHECK(gpu.vsync());

  CHECK(interval == 1);
}

TEST_CASE("vsync turned off before the first frame applies at the first frame") {
  oly::ecs::World world;
  Opened opened;
  Engine engine(world);

  provideWindow(engine, opened, {160, 200});
  engine.installPlugin<oly::sdl_renderer::Plugin>();

  const GpuDevice& gpu = *engine.frameService<GpuDevice>();
  oly::sdl_renderer::Device& device = engine.frameResource<oly::sdl_renderer::Device>();

  engine.frameResource<DisplaySettings>().vsync = false;
  engine.frame(0.0);

  int interval = -2;

  REQUIRE(SDL_GetRenderVSync(device.renderer(), &interval));

  CHECK_FALSE(gpu.vsync());
  CHECK(interval == 0);
}

TEST_CASE("with no HostWindow the role resolves to no provider and frames run") {
  oly::ecs::World world;
  Engine engine(world);

  engine.installPlugin<oly::sdl_renderer::Plugin>();

  engine.frame(0.0);
  engine.frame(1.0 / 60);

  CHECK(engine.frameService<GpuDevice>() == nullptr);
}

TEST_CASE("the receiver gets the whole window, with the letterbox bars, top to bottom in RGBA") {
  Recorded recorded;

  recorded.engine.addSystem<&drawQuadrants>(Render{}, "drawQuadrants");
  recorded.gpu().setFrameReceiver(&recorded.receiver);

  recorded.engine.frame(0.0);

  CHECK(recorded.receiver.calls == 1);
  checkQuadrants(recorded.receiver);
}

TEST_CASE("after a resize the receiver gets an image of the new size") {
  Recorded recorded;

  recorded.gpu().setFrameReceiver(&recorded.receiver);
  recorded.engine.frame(0.0);

  recorded.opened.window->resize(400, 300);
  recorded.engine.frame(1.0 / 60);

  CHECK(recorded.receiver.size.width == 400);
  CHECK(recorded.receiver.size.height == 300);
  CHECK(recorded.receiver.rowBytes >= 1600);
}

TEST_CASE("an exception of the receiver leaves the frame and the next frame delivers an image") {
  Recorded recorded;

  recorded.engine.addSystem<&drawQuadrants>(Render{}, "drawQuadrants");
  recorded.gpu().setFrameReceiver(&recorded.receiver);
  recorded.receiver.throws = true;

  CHECK_THROWS_WITH_AS(recorded.engine.frame(0.0), "receiver failed", std::runtime_error);

  recorded.receiver.throws = false;
  recorded.engine.frame(1.0 / 60);

  CHECK(recorded.receiver.calls == 2);
  checkQuadrants(recorded.receiver);
}

TEST_CASE("a receiver turned off gets no more images and another one is accepted") {
  Recorded recorded;
  CopyingReceiver other;

  recorded.gpu().setFrameReceiver(&recorded.receiver);
  recorded.engine.frame(0.0);

  recorded.gpu().setFrameReceiver(nullptr);
  recorded.engine.frame(1.0 / 60);

  recorded.gpu().setFrameReceiver(&other);
  recorded.engine.frame(2.0 / 60);

  CHECK(recorded.receiver.calls == 1);
  CHECK(other.calls == 1);
}

TEST_CASE("a frame that beginFrame refused gives the receiver nothing") {
  Recorded recorded;

  recorded.gpu().setFrameReceiver(&recorded.receiver);
  recorded.opened.window->reportNoPixels();

  recorded.engine.frame(0.0);

  CHECK(recorded.receiver.calls == 0);
}

TEST_CASE("state that a draw system left behind does not change the image and is still there after the frame") {
  Recorded recorded;
  LeftBehind& left = recorded.engine.insertFrameResource(LeftBehind{});

  recorded.engine.addSystem<&leaveStateBehind>(Render{}, "leaveStateBehind");
  recorded.gpu().setFrameReceiver(&recorded.receiver);
  left.texture = SDL_CreateTexture(recorded.renderer(), SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, 16, 16);

  REQUIRE(left.texture != nullptr);

  recorded.engine.frame(0.0);

  SDL_Renderer* renderer = recorded.renderer();
  const SDL_Texture* target = SDL_GetRenderTarget(renderer);

  SDL_SetRenderTarget(renderer, nullptr);

  SDL_Rect viewport{};
  SDL_Rect clip{};
  float scaleX = 0.0f;
  float scaleY = 0.0f;

  SDL_GetRenderViewport(renderer, &viewport);
  SDL_GetRenderClipRect(renderer, &clip);
  SDL_GetRenderScale(renderer, &scaleX, &scaleY);

  const Presentation presentation = presentationOf(*recorded.engine.tryFrameResource<oly::sdl_renderer::Device>());

  checkQuadrants(recorded.receiver);
  CHECK(target == left.texture);
  CHECK(SDL_RectsEqual(&viewport, &LeftViewport));
  CHECK(SDL_RectsEqual(&clip, &LeftClip));
  CHECK(scaleX == 3.0f);
  CHECK(scaleY == 3.0f);
  CHECK(presentation.width == 160);
  CHECK(presentation.height == 200);
  CHECK(presentation.mode == SDL_LOGICAL_PRESENTATION_LETTERBOX);
}

TEST_CASE("a game that never set a viewport still has none after a recorded frame") {
  Recorded recorded;

  recorded.gpu().setFrameReceiver(&recorded.receiver);

  recorded.engine.frame(0.0);

  CHECK(recorded.receiver.calls == 1);
  CHECK_FALSE(SDL_RenderViewportSet(recorded.renderer()));
}
