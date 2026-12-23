#include "oly/render2d/device.hpp"

#include <SDL3/SDL.h>
#include <doctest/doctest.h>

#include <array>
#include <optional>
#include <stdexcept>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/app/host_devices.hpp"
#include "oly/ecs/world.hpp"
#include "oly/native_host/window.hpp"
#include "oly/render2d/plugin.hpp"
#include "target_capture.hpp"

using oly::app::DisplaySettings;
using oly::app::Engine;
using oly::app::Extent;
using oly::app::FrameImage;
using oly::app::FrameReceiver;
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

  // Writes four quadrants, clockwise from the top left, straight into the target between x = 80 and x = 240: the bars beside them
  // keep the clear color.
  void uploadQuadrants(FrameRes<oly::render2d::Device> device) {
    constexpr uint32_t Width = 160;
    constexpr uint32_t Height = 200;

    SDL_GPUDevice* gpu = device->gpu();

    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    info.size = Width * Height * 4;

    SDL_GPUTransferBuffer* buffer = SDL_CreateGPUTransferBuffer(gpu, &info);
    auto* texels = static_cast<uint8_t*>(SDL_MapGPUTransferBuffer(gpu, buffer, false));

    for (uint32_t y = 0; y < Height; ++y) {
      for (uint32_t x = 0; x < Width; ++x) {
        const Color& top = x < Width / 2 ? Red : Green;
        const Color& bottom = x < Width / 2 ? White : Blue;
        const Color& color = y < Height / 2 ? top : bottom;
        uint8_t* texel = texels + (static_cast<size_t>(y) * Width + x) * 4;

        texel[0] = color[0];
        texel[1] = color[1];
        texel[2] = color[2];
        texel[3] = 255;
      }
    }

    SDL_UnmapGPUTransferBuffer(gpu, buffer);

    SDL_GPUTextureTransferInfo source{};
    source.transfer_buffer = buffer;

    SDL_GPUTextureRegion destination{};
    destination.texture = device->target();
    destination.x = 80;
    destination.w = Width;
    destination.h = Height;
    destination.d = 1;

    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(device->commandBuffer());

    SDL_UploadToGPUTexture(pass, &source, &destination, false);
    SDL_EndGPUCopyPass(pass);
    SDL_ReleaseGPUTransferBuffer(gpu, buffer);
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

  struct Session {
    oly::ecs::World world;
    CopyingReceiver receiver;
    Engine engine{world};

    Session() {
      installWindow(engine, Window({"device", WindowWidth, WindowHeight})).setLogicalSize({160, 200});
      engine.installPlugin<oly::render2d::Plugin>();
    }

    oly::render2d::Device& device() {
      return engine.frameResource<oly::render2d::Device>();
    }

    GpuDevice& gpu() {
      return *engine.frameService<GpuDevice>();
    }

    void addQuadrants() {
      engine.addSystem<&uploadQuadrants>(Render{}, "uploadQuadrants").after("render2d.drawFrame");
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

TEST_CASE("the receiver gets the whole window, with black bars, top to bottom in RGBA") {
  Session session;

  session.addQuadrants();
  session.gpu().setFrameReceiver(&session.receiver);

  session.engine.frame(0.0);

  CHECK(session.receiver.calls == 1);
  checkQuadrants(session.receiver);
}

TEST_CASE("after a resize the receiver gets an image of the new size") {
  Session session;

  session.gpu().setFrameReceiver(&session.receiver);
  session.engine.frame(0.0);

  Window& window = session.engine.frameResource<Window>();

  SDL_SetWindowSize(window.window(), 400, 300);
  SDL_SyncWindow(window.window());

  session.engine.frame(1.0 / 60);

  CHECK(session.receiver.size.width == 400);
  CHECK(session.receiver.size.height == 300);
  CHECK(session.receiver.rowBytes >= 1600);
}

TEST_CASE("an exception of the receiver leaves the frame and the next frame delivers an image") {
  Session session;

  session.addQuadrants();
  session.gpu().setFrameReceiver(&session.receiver);
  session.receiver.throws = true;

  CHECK_THROWS_WITH_AS(session.engine.frame(0.0), "receiver failed", std::runtime_error);

  session.receiver.throws = false;
  session.engine.frame(1.0 / 60);

  CHECK(session.receiver.calls == 2);
  checkQuadrants(session.receiver);
}

TEST_CASE("a receiver turned off gets no more images and another one is accepted") {
  Session session;
  CopyingReceiver other;

  session.gpu().setFrameReceiver(&session.receiver);
  session.engine.frame(0.0);

  session.gpu().setFrameReceiver(nullptr);
  session.engine.frame(1.0 / 60);

  session.gpu().setFrameReceiver(&other);
  session.engine.frame(2.0 / 60);

  CHECK(session.receiver.calls == 1);
  CHECK(other.calls == 1);
}

TEST_CASE("present with no beginFrame gives the receiver nothing") {
  Session session;

  session.gpu().setFrameReceiver(&session.receiver);

  session.gpu().present();

  CHECK(session.receiver.calls == 0);
}

TEST_CASE("the GPU time is measured with a receiver set, only while the statistics ask for it") {
  Session session;

  session.gpu().setFrameReceiver(&session.receiver);
  session.engine.frame(0.0);

  oly::render2d::Statistics& statistics = session.engine.frameResource<oly::render2d::Statistics>();

  session.engine.frame(1.0 / 60);

  const uint64_t nanosecondsWhileOff = statistics.gpuNanoseconds;

  statistics.measureGpu = true;

  for (int frame = 2; frame <= 4; ++frame) {
    session.engine.frame(frame / 60.0);
  }

  CHECK(nanosecondsWhileOff == 0);
  CHECK(statistics.gpuNanoseconds > 0);
  CHECK(session.receiver.calls == 5);
}
