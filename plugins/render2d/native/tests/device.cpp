#include "oly/render2d/device.hpp"

#include <SDL3/SDL.h>
#include <doctest/doctest.h>

#include <optional>
#include <stdexcept>

#include "oly/app/engine.hpp"
#include "oly/app/host_devices.hpp"
#include "oly/ecs/world.hpp"
#include "oly/native_host/window.hpp"
#include "oly/render2d/plugin.hpp"
#include "target_capture.hpp"

using oly::app::DisplaySettings;
using oly::app::Engine;
using oly::app::FrameRes;
using oly::app::GpuDevice;
using oly::app::Render;
using oly::native_host::installWindow;
using oly::native_host::Window;
using render2d_testing::Rgba;

namespace {

  constexpr int WindowWidth = 320;
  constexpr int WindowHeight = 200;

  struct Seen {
    bool commandBufferReached = false;
  };

  void drawWithDevice(FrameRes<oly::render2d::Device> device, FrameRes<Seen> seen) {
    seen->commandBufferReached = device->commandBuffer() != nullptr;
  }

  struct Session {
    oly::ecs::World world;
    Engine engine{world};

    Session() {
      installWindow(engine, Window({"device", WindowWidth, WindowHeight})).setLogicalSize({160, 200});
      engine.installPlugin<oly::render2d::Plugin>();
    }

    oly::render2d::Device& device() {
      return engine.frameResource<oly::render2d::Device>();
    }
  };

}

TEST_CASE("the device opens on the window and clears its target to black") {
  Session session;

  render2d_testing::addTargetCapture<Render>(session.engine);

  session.engine.frame(0.0);

  oly::render2d::Device& device = session.device();

  CHECK(device.targetSize().width == 320);
  CHECK(device.targetSize().height == 200);

  CHECK(render2d_testing::capturedPixel(session.engine, 10, 10) == Rgba{0, 0, 0, 255});
}

TEST_CASE("a resized window re-creates the target at its new pixel size") {
  Session session;

  session.engine.frame(0.0);

  Window& window = session.engine.frameResource<Window>();

  SDL_SetWindowSize(window.window(), 400, 300);
  SDL_SyncWindow(window.window());

  session.engine.frame(1.0 / 60);

  oly::render2d::Device& device = session.device();

  CHECK(device.targetSize().width == 400);
  CHECK(device.targetSize().height == 300);
}

TEST_CASE("a draw system reaches the device under its own type") {
  Session session;
  Seen& seen = session.engine.insertFrameResource(Seen{});

  session.engine.addSystem<&drawWithDevice>(Render{}, "drawWithDevice").after("render2d.drawFrame");

  session.engine.frame(0.0);

  CHECK(seen.commandBufferReached);
}

TEST_CASE("vsync turned off takes an unpaced present mode at the next frame and turns back on") {
  Session session;

  session.engine.frame(0.0);

  oly::render2d::Device& device = session.device();
  SDL_Window* window = session.engine.frameResource<Window>().window();
  const bool unpacedSupported = SDL_WindowSupportsGPUPresentMode(device.gpu(), window, SDL_GPU_PRESENTMODE_MAILBOX) || SDL_WindowSupportsGPUPresentMode(device.gpu(), window, SDL_GPU_PRESENTMODE_IMMEDIATE);

  const GpuDevice& gpu = *session.engine.frameService<GpuDevice>();
  const bool vsyncAtOpen = gpu.vsync();

  session.engine.frameResource<DisplaySettings>().vsync = false;

  const bool vsyncBeforeFrame = gpu.vsync();

  session.engine.frame(1.0 / 60);

  const bool vsyncWhenOff = gpu.vsync();

  session.engine.frameResource<DisplaySettings>().vsync = true;
  session.engine.frame(2.0 / 60);

  CHECK(vsyncAtOpen);
  CHECK(vsyncBeforeFrame);
  CHECK(vsyncWhenOff == !unpacedSupported);
  CHECK(gpu.vsync());
}

TEST_CASE("with no HostWindow the role resolves to no provider and frames run") {
  oly::ecs::World world;
  Engine engine(world);

  engine.installPlugin<oly::render2d::Plugin>();

  engine.frame(0.0);
  engine.frame(1.0 / 60);

  CHECK(engine.frameService<GpuDevice>() == nullptr);
}

TEST_CASE("the GPU time is measured only while the statistics ask for it") {
  Session session;

  session.engine.frame(0.0);

  oly::render2d::Statistics& statistics = session.engine.frameResource<oly::render2d::Statistics>();

  CHECK(statistics.gpuNanoseconds == 0);

  statistics.measureGpu = true;

  for (int frame = 1; frame <= 3; ++frame) {
    session.engine.frame(frame / 60.0);
  }

  CHECK(statistics.gpuNanoseconds > 0);
}

TEST_CASE("a swapchain texture that SDL fails to acquire stops the frame with SDL's message") {
  Session session;

  session.engine.frame(0.0);

  SDL_ReleaseWindowFromGPUDevice(session.device().gpu(), session.engine.frameResource<Window>().window());

  CHECK_THROWS_WITH_AS(session.engine.frame(1.0 / 60), doctest::Contains("SDL GPU swapchain texture: "), std::runtime_error);
}
