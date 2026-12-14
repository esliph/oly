#pragma once

#include <algorithm>
#include <cmath>

#include "oly/core/assert.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/shapes2d/schema.generated.hpp"

namespace oly::shapes2d {
  inline WorldCircle pose(const Circle& circle, const essentials2d::WorldTransform& transform) {
    OLY_ASSERT(circle.radius >= 0.0f, "pose: shapes2d::Circle radius=%g is negative", static_cast<double>(circle.radius));

    // The larger scale: an ellipse is out of scope, and the larger circle never misses an overlap the sprite shows.
    const float scale = std::max(std::abs(transform.scaleX), std::abs(transform.scaleY));

    return WorldCircle{transform.x, transform.y, circle.radius * scale};
  }

  inline Obb pose(const Box& box, const essentials2d::WorldTransform& transform) {
    OLY_ASSERT(box.halfWidth >= 0.0f && box.halfHeight >= 0.0f, "pose: shapes2d::Box halfWidth=%g halfHeight=%g is negative",
               static_cast<double>(box.halfWidth), static_cast<double>(box.halfHeight));

    // The Obb stores the cosine and the sine so that each per-pair function pays no trigonometry.
    return Obb{transform.x, transform.y, box.halfWidth * std::abs(transform.scaleX), box.halfHeight * std::abs(transform.scaleY),
               std::cos(transform.angle), std::sin(transform.angle)};
  }

  inline Aabb poseAxisAligned(const Box& box, const essentials2d::WorldTransform& transform) {
    OLY_ASSERT(box.halfWidth >= 0.0f && box.halfHeight >= 0.0f,
               "poseAxisAligned: shapes2d::Box halfWidth=%g halfHeight=%g is negative", static_cast<double>(box.halfWidth),
               static_cast<double>(box.halfHeight));

    const float halfWidth = box.halfWidth * std::abs(transform.scaleX);
    const float halfHeight = box.halfHeight * std::abs(transform.scaleY);

    return Aabb{transform.x - halfWidth, transform.y - halfHeight, transform.x + halfWidth, transform.y + halfHeight};
  }

  inline WorldCapsule pose(const Capsule& capsule, const essentials2d::WorldTransform& transform) {
    OLY_ASSERT(capsule.halfLength >= 0.0f && capsule.radius >= 0.0f,
               "pose: shapes2d::Capsule halfLength=%g radius=%g is negative", static_cast<double>(capsule.halfLength),
               static_cast<double>(capsule.radius));

    const float halfLength = capsule.halfLength * std::abs(transform.scaleX);
    const float offsetX = halfLength * std::cos(transform.angle);
    const float offsetY = halfLength * std::sin(transform.angle);

    return WorldCapsule{transform.x - offsetX, transform.y - offsetY, transform.x + offsetX, transform.y + offsetY,
                        capsule.radius * std::abs(transform.scaleY)};
  }

  constexpr Aabb bounds(const WorldCircle& circle) {
    return Aabb{circle.centerX - circle.radius, circle.centerY - circle.radius, circle.centerX + circle.radius,
                circle.centerY + circle.radius};
  }

  constexpr Aabb bounds(const Aabb& box) {
    return box;
  }

  inline Aabb bounds(const Obb& box) {
    const float extentX = box.halfWidth * std::abs(box.cosine) + box.halfHeight * std::abs(box.sine);
    const float extentY = box.halfWidth * std::abs(box.sine) + box.halfHeight * std::abs(box.cosine);

    return Aabb{box.centerX - extentX, box.centerY - extentY, box.centerX + extentX, box.centerY + extentY};
  }

  constexpr Aabb bounds(const WorldCapsule& capsule) {
    return Aabb{std::min(capsule.startX, capsule.endX) - capsule.radius, std::min(capsule.startY, capsule.endY) - capsule.radius,
                std::max(capsule.startX, capsule.endX) + capsule.radius, std::max(capsule.startY, capsule.endY) + capsule.radius};
  }

  namespace detail {
    struct LocalPoint {
      float x;
      float y;
    };

    inline LocalPoint toObbLocal(const Obb& box, float x, float y) {
      const float deltaX = x - box.centerX;
      const float deltaY = y - box.centerY;

      return LocalPoint{deltaX * box.cosine + deltaY * box.sine, -deltaX * box.sine + deltaY * box.cosine};
    }

    inline float pointSegmentDistanceSquared(float x, float y, float startX, float startY, float endX, float endY) {
      const float segmentX = endX - startX;
      const float segmentY = endY - startY;
      const float lengthSquared = segmentX * segmentX + segmentY * segmentY;
      float along = 0.0f;

      if (lengthSquared > 0.0f) {
        along = std::clamp(((x - startX) * segmentX + (y - startY) * segmentY) / lengthSquared, 0.0f, 1.0f);
      }

      const float deltaX = x - (startX + along * segmentX);
      const float deltaY = y - (startY + along * segmentY);

      return deltaX * deltaX + deltaY * deltaY;
    }
  }

  constexpr bool contains(const WorldCircle& circle, float x, float y) {
    const float deltaX = x - circle.centerX;
    const float deltaY = y - circle.centerY;

    return deltaX * deltaX + deltaY * deltaY <= circle.radius * circle.radius;
  }

  constexpr bool contains(const Aabb& box, float x, float y) {
    return x >= box.minX && x <= box.maxX && y >= box.minY && y <= box.maxY;
  }

  inline bool contains(const Obb& box, float x, float y) {
    const detail::LocalPoint local = detail::toObbLocal(box, x, y);

    return std::abs(local.x) <= box.halfWidth && std::abs(local.y) <= box.halfHeight;
  }

  inline bool contains(const WorldCapsule& capsule, float x, float y) {
    return detail::pointSegmentDistanceSquared(x, y, capsule.startX, capsule.startY, capsule.endX, capsule.endY) <= capsule.radius * capsule.radius;
  }
}
