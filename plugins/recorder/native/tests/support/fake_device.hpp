#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "oly/app/host_devices.hpp"

namespace recorder_testing {

  // A GpuDevice with no window: each present of a begun frame draws image n, from 0, whose pixel (x, y) is {x, y, n, 0}, each
  // modulo 256, and hands it to the receiver.
  class FakeDevice final : public oly::app::GpuDevice {
   private:
    std::vector<uint8_t> pixels_;
    uint32_t images_ = 0;

   public:
    oly::app::Extent size{32, 18};
    uint32_t padding = 0; // bytes after each row
    bool skip = false; // beginFrame refuses the frame
    oly::app::FrameReceiver* receiver = nullptr;

    bool beginFrame() override {
      return !skip;
    }

    void present() override {
      const uint32_t image = images_++;

      if (receiver == nullptr) {
        return;
      }

      const uint32_t rowBytes = size.width * 4 + padding;

      pixels_.assign(static_cast<size_t>(rowBytes) * size.height, 0xAA);

      for (uint32_t y = 0; y < size.height; ++y) {
        for (uint32_t x = 0; x < size.width; ++x) {
          uint8_t* pixel = pixels_.data() + static_cast<size_t>(y) * rowBytes + static_cast<size_t>(x) * 4;

          pixel[0] = static_cast<uint8_t>(x);
          pixel[1] = static_cast<uint8_t>(y);
          pixel[2] = static_cast<uint8_t>(image);
          pixel[3] = 0;
        }
      }

      receiver->receive({.pixels = pixels_, .size = size, .rowBytes = rowBytes});
    }

    void setVsync(bool) override {}

    bool vsync() const override {
      return false;
    }

    void setFrameReceiver(oly::app::FrameReceiver* newReceiver) override {
      receiver = newReceiver;
    }
  };

}
