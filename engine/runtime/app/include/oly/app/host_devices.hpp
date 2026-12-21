#pragma once

#include <cstdint>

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

  // The player's display options, a frame resource the Engine inserts from EngineConfig::display. It is the request: the
  // Engine hands a changed vsync to the GpuDevice before the next beginFrame, so a change written by an extraction system reaches it in
  // the same frame, and one written by a render system or between frames at the start of the next frame. The mode in effect is GpuDevice::vsync().
  struct DisplaySettings {
    bool vsync = true;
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
  };
}
