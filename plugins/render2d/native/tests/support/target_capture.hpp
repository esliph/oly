#pragma once

#include <SDL3/SDL_gpu.h>

#include <cstdint>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/app/host_devices.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/render2d/device.hpp"

namespace render2d_testing {
  struct Rgba {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t alpha;

    friend bool operator==(Rgba, Rgba) = default;
  };

  struct TargetCapture {
    SDL_GPUTransferBuffer* buffer = nullptr;
    oly::app::Extent size{0, 0};
    std::vector<uint8_t> pixels;
  };

  template <class Phase>
  struct CaptureAfter {};

  void captureTarget(oly::app::FrameRes<oly::render2d::Device> device, oly::app::FrameRes<TargetCapture> capture);

  // Adds a Frame phase after Phase whose system downloads the device's target into a transfer buffer each frame.
  template <class Phase>
  void addTargetCapture(oly::app::Engine& engine) {
    engine.insertFrameResource(TargetCapture{});
    engine.addPhase<CaptureAfter<Phase>>(oly::app::Frame{}).template after<Phase>();
    engine.addSystem<&captureTarget>(CaptureAfter<Phase>{}, "render2d_testing.captureTarget");
  }

  // Waits for the GPU, then reads pixel (x, y) of the last downloaded target, in window pixels.
  Rgba capturedPixel(oly::app::Engine& engine, uint32_t x, uint32_t y);
}
