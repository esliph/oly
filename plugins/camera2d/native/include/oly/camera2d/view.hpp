#pragma once

#include "oly/camera2d/schema.generated.hpp"
#include "oly/core/assert.hpp"
#include "oly/math/schema.generated.hpp"
#include "oly/shapes2d/schema.generated.hpp"

namespace oly::camera2d {

  // The logical size of the window, in the units of screen points. The game fills it; it is not in the save, so a load keeps the
  // size of the window that loads.
  struct Viewport {
    float width = 0.0f;
    float height = 0.0f;
  };

  inline void requireViewport([[maybe_unused]] const Viewport& viewport, [[maybe_unused]] const char* operation) {
    OLY_ASSERT(viewport.width > 0.0f && viewport.height > 0.0f, "{}: Viewport {:g}x{:g} is not above 0", operation, static_cast<double>(viewport.width), static_cast<double>(viewport.height));
  }

  inline math::Vector2 screenToWorld(const Camera& camera, const Viewport& viewport, const math::Vector2& point) {
    requireViewport(viewport, "screenToWorld");

    return math::Vector2{camera.x + (point.x - viewport.width / 2.0f) / camera.zoom, camera.y + (point.y - viewport.height / 2.0f) / camera.zoom};
  }

  inline math::Vector2 worldToScreen(const Camera& camera, const Viewport& viewport, const math::Vector2& point) {
    requireViewport(viewport, "worldToScreen");

    return math::Vector2{(point.x - camera.x) * camera.zoom + viewport.width / 2.0f, (point.y - camera.y) * camera.zoom + viewport.height / 2.0f};
  }

  inline shapes2d::Aabb visibleArea(const Camera& camera, const Viewport& viewport) {
    requireViewport(viewport, "visibleArea");

    const math::Vector2 minimum = screenToWorld(camera, viewport, {0.0f, 0.0f});
    const math::Vector2 maximum = screenToWorld(camera, viewport, {viewport.width, viewport.height});

    return shapes2d::Aabb{minimum.x, minimum.y, maximum.x, maximum.y};
  }

}
