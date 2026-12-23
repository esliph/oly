#include "oly/canvas2d/canvas.hpp"

#include <cmath>
#include <numbers>

#include "oly/core/assert.hpp"

namespace oly::canvas2d {

  Canvas::Canvas(render2d::TriangleList& triangles) noexcept
    : triangles_(&triangles) {}

  void Canvas::setLayer(int16_t layer) noexcept {
    layer_ = layer;
  }

  void Canvas::setBlend(render2d::Blend blend) noexcept {
    blend_ = blend;
  }

  void Canvas::setSampling(render2d::Sampling sampling) noexcept {
    sampling_ = sampling;
  }

  void Canvas::setSpace(render2d::Space space) noexcept {
    space_ = space;
  }

  void Canvas::triangle(const math::Vector2 (&points)[3], const render2d::Color (&colors)[3]) {
    polygon(std::span<const math::Vector2>(points), std::span<const render2d::Color>(colors));
  }

  void Canvas::triangle(const math::Vector2 (&points)[3], render2d::Color color) {
    polygon(std::span<const math::Vector2>(points), color);
  }

  void Canvas::quad(const math::Vector2 (&points)[4], const render2d::Color (&colors)[4]) {
    polygon(std::span<const math::Vector2>(points), std::span<const render2d::Color>(colors));
  }

  void Canvas::quad(const math::Vector2 (&points)[4], render2d::Color color) {
    polygon(std::span<const math::Vector2>(points), color);
  }

  void Canvas::polygon(std::span<const math::Vector2> points, std::span<const render2d::Color> colors) {
    OLY_ASSERT(points.size() >= 3, "polygon: {} points, fewer than 3", points.size());
    OLY_ASSERT(colors.size() == points.size(), "polygon: {} colors for {} points", colors.size(), points.size());

    appendFan(static_cast<uint32_t>(points.size()), {});

    for (size_t index = 0; index < points.size(); ++index) {
      pushVertex(points[index], colors[index]);
    }
  }

  void Canvas::polygon(std::span<const math::Vector2> points, render2d::Color color) {
    OLY_ASSERT(points.size() >= 3, "polygon: {} points, fewer than 3", points.size());

    appendFan(static_cast<uint32_t>(points.size()), {});

    for (const math::Vector2& point : points) {
      pushVertex(point, color);
    }
  }

  void Canvas::ellipse(math::Vector2 center, math::Vector2 radii, render2d::Color color, uint32_t segments) {
    ellipse(center, radii, color, color, segments);
  }

  void Canvas::ellipse(math::Vector2 center, math::Vector2 radii, render2d::Color centerColor, render2d::Color edgeColor, uint32_t segments) {
    OLY_ASSERT(segments >= 3, "ellipse: {} segments, fewer than 3", segments);

    const uint32_t first = static_cast<uint32_t>(triangles_->vertices.size());

    for (uint32_t segment = 0; segment < segments; ++segment) {
      triangles_->indices.push_back(first);
      triangles_->indices.push_back(first + 1 + segment);
      triangles_->indices.push_back(first + 1 + (segment + 1) % segments);
    }

    countInBatch(3 * segments, {});
    pushVertex(center, centerColor);

    const float step = 2.0f * std::numbers::pi_v<float> / static_cast<float>(segments);

    for (uint32_t segment = 0; segment < segments; ++segment) {
      const math::Vector2 direction = math::directionOf(step * static_cast<float>(segment));

      pushVertex({center.x + radii.x * direction.x, center.y + radii.y * direction.y}, edgeColor);
    }
  }

  void Canvas::appendFan(uint32_t pointCount, assets::Handle<render2d::Atlas> atlas) {
    const uint32_t first = static_cast<uint32_t>(triangles_->vertices.size());

    for (uint32_t corner = 1; corner + 1 < pointCount; ++corner) {
      triangles_->indices.push_back(first);
      triangles_->indices.push_back(first + corner);
      triangles_->indices.push_back(first + corner + 1);
    }

    countInBatch(3 * (pointCount - 2), atlas);
  }

  // Indices that no batch counts, appended by the game, break the run: a new batch leaves them out.
  void Canvas::countInBatch(uint32_t indexCount, assets::Handle<render2d::Atlas> atlas) {
    const uint32_t firstIndex = static_cast<uint32_t>(triangles_->indices.size()) - indexCount;

    if (!triangles_->batches.empty()) {
      render2d::TriangleBatch& last = triangles_->batches.back();

      const bool hasSameState = last.layer == layer_ && last.blend == blend_ && last.sampling == sampling_ && last.space == space_ && last.atlas == atlas;
      const bool isAdjacent = last.firstIndex + last.indexCount == firstIndex;

      if (hasSameState && isAdjacent) {
        last.indexCount += indexCount;
        return;
      }
    }

    triangles_->batches.push_back({atlas, firstIndex, indexCount, layer_, blend_, sampling_, space_});
  }

  void Canvas::pushVertex(math::Vector2 position, render2d::Color color) {
    triangles_->vertices.push_back({position.x, position.y, 0.0f, 0.0f, color});
  }

}
