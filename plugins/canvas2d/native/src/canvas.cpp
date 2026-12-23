#include "oly/canvas2d/canvas.hpp"

#include <cmath>
#include <numbers>

#include "oly/core/assert.hpp"

namespace oly::canvas2d {

  namespace {

    // Zero when the two points are equal, so a zero-length segment gives no direction.
    math::Vector2 directionBetween(math::Vector2 from, math::Vector2 to) {
      return math::normalizeOr(to - from, {0.0f, 0.0f});
    }

    // When the two directions cancel out the point keeps the one that arrives, and with none it uses (1, 0).
    math::Vector2 tangentAt(std::span<const RibbonPoint> points, size_t index) {
      math::Vector2 arriving{0.0f, 0.0f};
      math::Vector2 leaving{0.0f, 0.0f};

      if (index > 0) {
        arriving = directionBetween(points[index - 1].position, points[index].position);
      }

      if (index + 1 < points.size()) {
        leaving = directionBetween(points[index].position, points[index + 1].position);
      }

      return math::normalizeOr(arriving + leaving, math::normalizeOr(arriving, {1.0f, 0.0f}));
    }

  }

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

  render2d::Sampling Canvas::sampling() const noexcept {
    return sampling_;
  }

  render2d::Space Canvas::space() const noexcept {
    return space_;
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

  void Canvas::line(math::Vector2 from, math::Vector2 to, float width, render2d::Color color) {
    line(from, to, width, color, color);
  }

  void Canvas::line(math::Vector2 from, math::Vector2 to, float width, render2d::Color fromColor, render2d::Color toColor) {
    const math::Vector2 direction = directionBetween(from, to);

    if (direction.x == 0.0f && direction.y == 0.0f) {
      return;
    }

    const math::Vector2 side = math::perpendicular(direction) * (width / 2.0f);

    quad({from + side, to + side, to - side, from - side}, {fromColor, toColor, toColor, fromColor});
  }

  void Canvas::ribbon(std::span<const RibbonPoint> points) {
    if (points.size() < 2) {
      return;
    }

    const uint32_t first = static_cast<uint32_t>(triangles_->vertices.size());
    const uint32_t segmentCount = static_cast<uint32_t>(points.size() - 1);

    for (uint32_t segment = 0; segment < segmentCount; ++segment) {
      const uint32_t base = first + 2 * segment;

      for (const uint32_t corner : {0u, 2u, 3u, 0u, 3u, 1u}) {
        triangles_->indices.push_back(base + corner);
      }
    }

    countInBatch(6 * segmentCount, {});

    for (size_t index = 0; index < points.size(); ++index) {
      const RibbonPoint& point = points[index];
      const math::Vector2 side = math::perpendicular(tangentAt(points, index)) * (point.width / 2.0f);

      pushVertex(point.position + side, point.color);
      pushVertex(point.position - side, point.color);
    }
  }

  void Canvas::sprite(assets::Handle<render2d::Atlas> atlasHandle, const render2d::Atlas& atlas, uint32_t index, math::Vector2 center, math::Vector2 size, float angle, render2d::Color tint) {
    if (index >= atlas.rectangles.size()) {
      return;
    }

    const float inset = sampling_ == render2d::Sampling::Linear ? 0.5f : 0.0f;

    appendImage(atlasHandle, atlas.rectangles[index], inset, center, size, angle, tint);
  }

  void Canvas::image(assets::Handle<render2d::Atlas> atlasHandle, const render2d::AtlasRectangle& rectangle, math::Vector2 center, math::Vector2 size, float angle, render2d::Color tint) {
    appendImage(atlasHandle, rectangle, 0.0f, center, size, angle, tint);
  }

  void Canvas::appendImage(assets::Handle<render2d::Atlas> atlasHandle, const render2d::AtlasRectangle& rectangle, float inset, math::Vector2 center, math::Vector2 size, float angle, render2d::Color tint) {
    const float left = static_cast<float>(rectangle.x) + inset;
    const float top = static_cast<float>(rectangle.y) + inset;
    const float right = static_cast<float>(rectangle.x + rectangle.width) - inset;
    const float bottom = static_cast<float>(rectangle.y + rectangle.height) - inset;

    const math::Vector2 halfWidth = math::rotate({size.x / 2.0f, 0.0f}, angle);
    const math::Vector2 halfHeight = math::rotate({0.0f, size.y / 2.0f}, angle);

    appendFan(4, atlasHandle);
    pushVertex(center - halfWidth - halfHeight, tint, {left, top});
    pushVertex(center + halfWidth - halfHeight, tint, {right, top});
    pushVertex(center + halfWidth + halfHeight, tint, {right, bottom});
    pushVertex(center - halfWidth + halfHeight, tint, {left, bottom});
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

  void Canvas::pushVertex(math::Vector2 position, render2d::Color color, math::Vector2 texel) {
    triangles_->vertices.push_back({position.x, position.y, texel.x, texel.y, color});
  }

}
