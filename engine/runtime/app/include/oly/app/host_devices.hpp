#pragma once

#include <cstdint>
#include <span>

namespace oly::app {

  struct Extent {
    uint32_t width;
    uint32_t height;
  };

  // In window pixels: where the logical area lands, letterboxed.
  struct Viewport {
    float x;
    float y;
    float width;
    float height;
  };

  // Integer scale is not required: the logical area keeps its aspect ratio and is centered.
  Viewport letterbox(Extent pixels, Extent logical) noexcept;

  class HostWindow {
   public:
    virtual ~HostWindow() = default;

    virtual void* nativeHandle() const noexcept = 0;
    virtual Extent pixelSize() const noexcept = 0;
    virtual Extent logicalSize() const noexcept = 0;
    virtual void setLogicalSize(Extent size) = 0;
  };

  // The player's request, a frame resource; the mode in effect is GpuDevice::vsync(). A change written by an extraction system reaches the
  // device in the same frame, and one written by a render system or between frames at the start of the next frame.
  struct DisplaySettings {
    bool vsync = true;
  };

  // A finished frame as the GpuDevice hands it over: the whole window in window pixels, letterbox bars and the Overlay phase
  // included.
  struct FrameImage {
    std::span<const uint8_t> pixels; // rows from top to bottom, four bytes a pixel: red, green, blue and an alpha with no meaning
    Extent size;
    uint32_t rowBytes; // may be above size.width * 4
  };

  class FrameReceiver {
   public:
    virtual ~FrameReceiver() = default;

    // Called by GpuDevice::present on the thread that called Engine::frame. image.pixels is valid only inside the call.
    virtual void receive(const FrameImage& image) = 0;
  };

  class GpuDevice {
   public:
    virtual ~GpuDevice() = default;

    // False when there is nothing to draw on (the window is minimized); the frame phases are then skipped.
    virtual bool beginFrame() = 0;
    virtual void present() = 0;
    // The request applies at the next beginFrame; the device may refuse it (the window or the driver).
    virtual void setVsync(bool enabled) = 0;
    // The mode in effect, which may differ from the last request.
    virtual bool vsync() const = 0;
    // While a receiver is set, each present of a begun frame calls it once before it returns, and what it throws leaves present.
    // nullptr turns it off. There is one receiver: setting another over it is a contract error. The device does not own it.
    virtual void setFrameReceiver(FrameReceiver* receiver) = 0;
  };

}
