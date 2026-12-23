#pragma once

#include <algorithm>
#include <limits>

#include "oly/camera2d/view.hpp"

namespace oly::camera2d {

  inline constexpr CameraBounds Unbounded{-std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity()};

  inline float insideAxis(float center, float minimum, float maximum, float halfView) {
    const float lowest = minimum + halfView;
    const float highest = maximum - halfView;

    if (lowest > highest) {
      return (minimum + maximum) / 2.0f;
    }

    return std::clamp(center, lowest, highest);
  }

  // Keeps the visible area inside the bounds. Applying it twice gives the same bits as once.
  inline Camera insideBounds(Camera camera, const CameraBounds& bounds, const Viewport& viewport) {
    OLY_ASSERT(bounds.minX <= bounds.maxX && bounds.minY <= bounds.maxY, "insideBounds: CameraBounds minX={:g} minY={:g} maxX={:g} maxY={:g} are inverted", static_cast<double>(bounds.minX),
               static_cast<double>(bounds.minY), static_cast<double>(bounds.maxX), static_cast<double>(bounds.maxY));

    const bool isUnbounded = bounds.minX == Unbounded.minX && bounds.minY == Unbounded.minY && bounds.maxX == Unbounded.maxX && bounds.maxY == Unbounded.maxY;

    if (isUnbounded) {
      return camera;
    }

    OLY_ASSERT(viewport.width > 0.0f && viewport.height > 0.0f, "insideBounds: CameraBounds are finite and Viewport {:g}x{:g} is not above 0", static_cast<double>(viewport.width),
               static_cast<double>(viewport.height));

    camera.x = insideAxis(camera.x, bounds.minX, bounds.maxX, viewport.width / 2.0f / camera.zoom);
    camera.y = insideAxis(camera.y, bounds.minY, bounds.maxY, viewport.height / 2.0f / camera.zoom);

    return camera;
  }

}
