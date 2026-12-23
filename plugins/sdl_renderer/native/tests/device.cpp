#include "oly/sdl_renderer/device.hpp"

#include <SDL3/SDL.h>
#include <doctest/doctest.h>

#include <memory>
#include <stdexcept>

#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/host_devices.hpp"
#include "oly/sdl_renderer/plugin.hpp"

using oly::app::DisplaySettings;
using oly::app::Engine;
using oly::app::Extent;
using oly::app::FrameRes;
using oly::app::GpuDevice;
using oly::app::HostWindow;
using oly::app::Render;

namespace {

  class TestWindow final : public HostWindow {
   private:
    SDL_Window* window_;
    Extent logicalSize_;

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

    Extent pixelSize() const noexcept override {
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
