// What the recorder adds to a frame once the device has read it back: one copy of a 1920 x 1080 image and its write into the
// pipe of an encoder that discards it.
#include <benchmark/benchmark.h>

#include <cstdint>
#include <memory>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/app/host_devices.hpp"
#include "oly/ecs/world.hpp"
#include "oly/recorder/plugin.hpp"

namespace {

  constexpr uint32_t Width = 1920;
  constexpr uint32_t Height = 1080;

  // Hands the same image each frame, so that nothing but the recorder is measured.
  class ReadyDevice final : public oly::app::GpuDevice {
   private:
    std::vector<uint8_t> pixels_ = std::vector<uint8_t>(static_cast<size_t>(Width) * Height * 4, 127);
    oly::app::FrameReceiver* receiver_ = nullptr;

   public:
    bool beginFrame() override {
      return true;
    }

    void present() override {
      if (receiver_ != nullptr) {
        receiver_->receive({.pixels = pixels_, .size = {Width, Height}, .rowBytes = Width * 4});
      }
    }

    void setVsync(bool) override {}

    bool vsync() const override {
      return false;
    }

    void setFrameReceiver(oly::app::FrameReceiver* receiver) override {
      receiver_ = receiver;
    }
  };

  void BM_Image(benchmark::State& state) {
    oly::ecs::World world;
    oly::app::Engine engine(world);

    engine.provideFrameService<oly::app::GpuDevice, ReadyDevice>("ready", [](oly::app::Engine&) { return std::make_unique<ReadyDevice>(); });
    engine.installPlugin<oly::recorder::Plugin>(oly::recorder::Config{.video = "discarded.raw", .encoder = OLY_TEST_ENCODER, .encoderArguments = {"--discard"}});

    double now = 0.0;

    // Starts the encoder outside the measurement.
    engine.frame(now);

    for (auto _ : state) {
      now += engine.fixedDeltaTime();
      engine.frame(now);
    }

    engine.plugin<oly::recorder::Plugin>().finish();
    state.SetBytesProcessed(static_cast<int64_t>(state.iterations()) * Width * Height * 4);
  }

  BENCHMARK(BM_Image)->Unit(benchmark::kMillisecond)->UseRealTime();

}

BENCHMARK_MAIN();
