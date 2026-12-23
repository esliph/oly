// A 1920 x 1080 frame with nothing drawn, without (0) and with (1) a FrameReceiver that ignores the image: the difference is
// the cost of reading the frame back. Run it with SDL_VIDEO_DRIVER=dummy.
#include <SDL3/SDL.h>
#include <benchmark/benchmark.h>

#include <stdexcept>

#include "oly/app/host_devices.hpp"
#include "oly/sdl_renderer/device.hpp"

namespace {

  constexpr uint32_t Width = 1920;
  constexpr uint32_t Height = 1080;

  class BenchWindow final : public oly::app::HostWindow {
   private:
    SDL_Window* window_ = nullptr;

   public:
    BenchWindow() {
      if (SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        window_ = SDL_CreateWindow("sdl_renderer bench", Width, Height, 0);
      }

      if (window_ == nullptr) {
        throw std::runtime_error(SDL_GetError());
      }
    }

    ~BenchWindow() override {
      SDL_DestroyWindow(window_);
      SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }

    BenchWindow(const BenchWindow&) = delete;
    BenchWindow& operator=(const BenchWindow&) = delete;

    void* nativeHandle() const noexcept override {
      return window_;
    }

    oly::app::Extent pixelSize() const noexcept override {
      return {Width, Height};
    }

    oly::app::Extent logicalSize() const noexcept override {
      return {Width, Height};
    }

    void setLogicalSize(oly::app::Extent) override {}
  };

  struct IgnoringReceiver final : oly::app::FrameReceiver {
    void receive(const oly::app::FrameImage& image) override {
      benchmark::DoNotOptimize(image.pixels.data());
    }
  };

  void BM_Frame(benchmark::State& state) {
    BenchWindow window;
    oly::sdl_renderer::Device device(window);
    IgnoringReceiver receiver;

    device.setVsync(false);

    if (state.range(0) != 0) {
      device.setFrameReceiver(&receiver);
    }

    for (auto _ : state) {
      if (!device.beginFrame()) {
        state.SkipWithError("the device gave no frame");

        break;
      }

      device.present();
    }
  }

  BENCHMARK(BM_Frame)->Arg(0)->Arg(1)->Unit(benchmark::kMillisecond)->UseRealTime();

}

BENCHMARK_MAIN();
