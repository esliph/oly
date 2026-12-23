#include "oly/app/host_devices.hpp"

#include <cmath>

namespace oly::app {

  // Matches SDL3's letterbox rounding, so the pointer and the picture agree to the pixel.
  Viewport letterbox(Extent pixels, Extent logical) noexcept {
    const bool hasEmptyExtent = pixels.width == 0 || pixels.height == 0 || logical.width == 0 || logical.height == 0;

    if (hasEmptyExtent) {
      return {0.0f, 0.0f, 0.0f, 0.0f};
    }

    const float pixelsWidth = static_cast<float>(pixels.width);
    const float pixelsHeight = static_cast<float>(pixels.height);
    const float logicalWidth = static_cast<float>(logical.width);
    const float logicalHeight = static_cast<float>(logical.height);

    if (logicalWidth / logicalHeight > pixelsWidth / pixelsHeight) {
      const float height = std::floor(logicalHeight * (pixelsWidth / logicalWidth));
      return {0.0f, (pixelsHeight - height) / 2.0f, pixelsWidth, height};
    }

    const float width = std::floor(logicalWidth * (pixelsHeight / logicalHeight));

    return {(pixelsWidth - width) / 2.0f, 0.0f, width, pixelsHeight};
  }

}
