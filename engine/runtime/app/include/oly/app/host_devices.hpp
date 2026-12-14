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

  class GpuDevice {
   public:
    virtual ~GpuDevice() = default;

    // False when there is nothing to draw on (the window is minimized); the frame phases are then skipped.
    virtual bool beginFrame() = 0;
    virtual void present() = 0;
  };
}
