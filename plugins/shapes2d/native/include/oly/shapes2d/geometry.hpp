#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

#include "oly/core/assert.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/shapes2d/schema.generated.hpp"

namespace oly::shapes2d {

  inline WorldCircle pose(const Circle& circle, const essentials2d::WorldTransform& transform) {
    OLY_ASSERT(circle.radius >= 0.0f, "pose: shapes2d::Circle radius={:g} is negative", static_cast<double>(circle.radius));

    // The larger scale: an ellipse is out of scope, and the larger circle never misses an overlap the sprite shows.
    const float scale = std::max(std::abs(transform.scaleX), std::abs(transform.scaleY));

    return WorldCircle{transform.x, transform.y, circle.radius * scale};
  }

  inline Obb pose(const Box& box, const essentials2d::WorldTransform& transform) {
    OLY_ASSERT(box.halfWidth >= 0.0f && box.halfHeight >= 0.0f, "pose: shapes2d::Box halfWidth={:g} halfHeight={:g} is negative",
               static_cast<double>(box.halfWidth), static_cast<double>(box.halfHeight));

    // The Obb stores the cosine and the sine so that each per-pair function pays no trigonometry.
    return Obb{transform.x, transform.y, box.halfWidth * std::abs(transform.scaleX), box.halfHeight * std::abs(transform.scaleY),
               std::cos(transform.angle), std::sin(transform.angle)};
  }

  inline Aabb poseAxisAligned(const Box& box, const essentials2d::WorldTransform& transform) {
    OLY_ASSERT(box.halfWidth >= 0.0f && box.halfHeight >= 0.0f,
               "poseAxisAligned: shapes2d::Box halfWidth={:g} halfHeight={:g} is negative", static_cast<double>(box.halfWidth),
               static_cast<double>(box.halfHeight));

    const float halfWidth = box.halfWidth * std::abs(transform.scaleX);
    const float halfHeight = box.halfHeight * std::abs(transform.scaleY);

    return Aabb{transform.x - halfWidth, transform.y - halfHeight, transform.x + halfWidth, transform.y + halfHeight};
  }

  inline WorldCapsule pose(const Capsule& capsule, const essentials2d::WorldTransform& transform) {
    OLY_ASSERT(capsule.halfLength >= 0.0f && capsule.radius >= 0.0f,
               "pose: shapes2d::Capsule halfLength={:g} radius={:g} is negative", static_cast<double>(capsule.halfLength),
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

    constexpr float nearestInRange(float value, float minimum, float maximum) {
      if (value < minimum) {
        return minimum;
      }

      if (value > maximum) {
        return maximum;
      }

      return value;
    }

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

    inline float orientation(float originX, float originY, float firstX, float firstY, float secondX, float secondY) {
      return (firstX - originX) * (secondY - originY) - (firstY - originY) * (secondX - originX);
    }

    inline bool segmentsCross(float startX, float startY, float endX, float endY, float otherStartX, float otherStartY, float otherEndX, float otherEndY) {
      const float otherStartSide = orientation(startX, startY, endX, endY, otherStartX, otherStartY);
      const float otherEndSide = orientation(startX, startY, endX, endY, otherEndX, otherEndY);
      const float startSide = orientation(otherStartX, otherStartY, otherEndX, otherEndY, startX, startY);
      const float endSide = orientation(otherStartX, otherStartY, otherEndX, otherEndY, endX, endY);

      return ((otherStartSide > 0.0f && otherEndSide < 0.0f) || (otherStartSide < 0.0f && otherEndSide > 0.0f)) && ((startSide > 0.0f && endSide < 0.0f) || (startSide < 0.0f && endSide > 0.0f));
    }

    // Zero when the segments properly cross, else the closest pair has an end of one segment: four point-segment
    // distances. The parametric closest-points formula divides by zero for parallel and zero-length segments.
    inline float segmentSegmentDistanceSquared(float startX, float startY, float endX, float endY, float otherStartX, float otherStartY, float otherEndX, float otherEndY) {
      if (segmentsCross(startX, startY, endX, endY, otherStartX, otherStartY, otherEndX, otherEndY)) {
        return 0.0f;
      }

      return std::min(std::min(pointSegmentDistanceSquared(startX, startY, otherStartX, otherStartY, otherEndX, otherEndY),
                               pointSegmentDistanceSquared(endX, endY, otherStartX, otherStartY, otherEndX, otherEndY)),
                      std::min(pointSegmentDistanceSquared(otherStartX, otherStartY, startX, startY, endX, endY),
                               pointSegmentDistanceSquared(otherEndX, otherEndY, startX, startY, endX, endY)));
    }

    inline Obb toObb(const Aabb& box) {
      return Obb{(box.minX + box.maxX) / 2, (box.minY + box.maxY) / 2, (box.maxX - box.minX) / 2, (box.maxY - box.minY) / 2, 1.0f,
                 0.0f};
    }

    inline bool separatedOnAxis(const Obb& first, const Obb& second, float axisX, float axisY) {
      const float firstReach = first.halfWidth * std::abs(first.cosine * axisX + first.sine * axisY) + first.halfHeight * std::abs(-first.sine * axisX + first.cosine * axisY);
      const float secondReach = second.halfWidth * std::abs(second.cosine * axisX + second.sine * axisY) + second.halfHeight * std::abs(-second.sine * axisX + second.cosine * axisY);
      const float distance = std::abs((second.centerX - first.centerX) * axisX + (second.centerY - first.centerY) * axisY);

      return distance > firstReach + secondReach;
    }

    // When the segment is outside the box, its distance to the box is its distance to the boundary.
    inline float segmentAabbDistanceSquared(float startX, float startY, float endX, float endY, const Aabb& box) {
      const bool startInside = startX >= box.minX && startX <= box.maxX && startY >= box.minY && startY <= box.maxY;
      const bool endInside = endX >= box.minX && endX <= box.maxX && endY >= box.minY && endY <= box.maxY;

      if (startInside || endInside) {
        return 0.0f;
      }

      return std::min(std::min(segmentSegmentDistanceSquared(startX, startY, endX, endY, box.minX, box.minY, box.maxX, box.minY),
                               segmentSegmentDistanceSquared(startX, startY, endX, endY, box.maxX, box.minY, box.maxX, box.maxY)),
                      std::min(segmentSegmentDistanceSquared(startX, startY, endX, endY, box.maxX, box.maxY, box.minX, box.maxY),
                               segmentSegmentDistanceSquared(startX, startY, endX, endY, box.minX, box.maxY, box.minX, box.minY)));
    }

    inline void checkRayArguments([[maybe_unused]] const Ray& ray, [[maybe_unused]] float maxDistance) {
      [[maybe_unused]] const float lengthSquared = ray.directionX * ray.directionX + ray.directionY * ray.directionY;

      OLY_ASSERT(std::abs(lengthSquared - 1.0f) <= 1.0e-4f, "raycast: shapes2d::Ray direction length={:g} is not 1",
                 static_cast<double>(std::sqrt(lengthSquared)));
      OLY_ASSERT(std::isfinite(maxDistance) && maxDistance >= 0.0f, "raycast: maxDistance={:g} must be finite and >= 0",
                 static_cast<double>(maxDistance));
    }

    inline std::optional<RayHit> raycastCircle(const Ray& ray, float maxDistance, const WorldCircle& circle) {
      const float offsetX = ray.originX - circle.centerX;
      const float offsetY = ray.originY - circle.centerY;
      const float directionSquared = ray.directionX * ray.directionX + ray.directionY * ray.directionY;
      const float ahead = -(offsetX * ray.directionX + offsetY * ray.directionY) / directionSquared;
      const float perpendicularX = offsetX + ahead * ray.directionX;
      const float perpendicularY = offsetY + ahead * ray.directionY;
      const float discriminant = circle.radius * circle.radius - (perpendicularX * perpendicularX + perpendicularY * perpendicularY);

      if (ahead < 0.0f || discriminant < 0.0f) {
        return std::nullopt;
      }

      const float root = std::sqrt(discriminant / directionSquared);
      // The caps of a capsule skip the circle's contains guard, so rounding may put an origin on their boundary below 0.
      const float distance = std::max(0.0f, ahead - root);

      if (distance > maxDistance) {
        return std::nullopt;
      }

      if (circle.radius == 0.0f) {
        return RayHit{distance, -ray.directionX, -ray.directionY};
      }

      return RayHit{distance, (perpendicularX - root * ray.directionX) / circle.radius, (perpendicularY - root * ray.directionY) / circle.radius};
    }

    struct SlabHit {
      float distance;
      float normalX;
      float normalY;
      bool alongX;
    };

    // An axis with no direction is unbounded inside its slab and a miss outside it, so no division by zero.
    inline bool slabInterval(float origin, float direction, float minimum, float maximum, float& entry, float& exit) {
      if (direction == 0.0f) {
        entry = -std::numeric_limits<float>::infinity();
        exit = std::numeric_limits<float>::infinity();

        return origin >= minimum && origin <= maximum;
      }

      const float first = (minimum - origin) / direction;
      const float second = (maximum - origin) / direction;

      entry = std::min(first, second);
      exit = std::max(first, second);

      return true;
    }

    inline std::optional<SlabHit> raycastSlabs(float originX, float originY, float directionX, float directionY, const Aabb& box, float maxDistance) {
      float entryX = 0.0f;
      float exitX = 0.0f;
      float entryY = 0.0f;
      float exitY = 0.0f;

      if (!slabInterval(originX, directionX, box.minX, box.maxX, entryX, exitX) || !slabInterval(originY, directionY, box.minY, box.maxY, entryY, exitY)) {
        return std::nullopt;
      }

      const bool alongX = entryX >= entryY;
      const float entry = alongX ? entryX : entryY;

      const bool isMiss = entry < 0.0f || entry > std::min(exitX, exitY) || entry > maxDistance;

      if (isMiss) {
        return std::nullopt;
      }

      if (alongX) {
        return SlabHit{entry, directionX > 0.0f ? -1.0f : 1.0f, 0.0f, true};
      }

      return SlabHit{entry, 0.0f, directionY > 0.0f ? -1.0f : 1.0f, false};
    }

    inline std::optional<SlabHit> raycastObb(const Ray& ray, float maxDistance, const Obb& box) {
      const LocalPoint origin = toObbLocal(box, ray.originX, ray.originY);
      const float directionX = ray.directionX * box.cosine + ray.directionY * box.sine;
      const float directionY = -ray.directionX * box.sine + ray.directionY * box.cosine;
      const std::optional<SlabHit> hit = raycastSlabs(origin.x, origin.y, directionX, directionY, Aabb{-box.halfWidth, -box.halfHeight, box.halfWidth, box.halfHeight}, maxDistance);

      if (!hit) {
        return std::nullopt;
      }

      return SlabHit{hit->distance, hit->normalX * box.cosine - hit->normalY * box.sine, hit->normalX * box.sine + hit->normalY * box.cosine, hit->alongX};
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

  constexpr bool overlaps(const WorldCircle& first, const WorldCircle& second) {
    const float deltaX = second.centerX - first.centerX;
    const float deltaY = second.centerY - first.centerY;
    const float radiusSum = first.radius + second.radius;

    return deltaX * deltaX + deltaY * deltaY <= radiusSum * radiusSum;
  }

  constexpr bool overlaps(const WorldCircle& circle, const Aabb& box) {
    const float nearestX = detail::nearestInRange(circle.centerX, box.minX, box.maxX);
    const float nearestY = detail::nearestInRange(circle.centerY, box.minY, box.maxY);
    const float deltaX = circle.centerX - nearestX;
    const float deltaY = circle.centerY - nearestY;

    return deltaX * deltaX + deltaY * deltaY <= circle.radius * circle.radius;
  }

  inline bool overlaps(const WorldCircle& circle, const Obb& box) {
    const detail::LocalPoint local = detail::toObbLocal(box, circle.centerX, circle.centerY);
    return overlaps(WorldCircle{local.x, local.y, circle.radius}, Aabb{-box.halfWidth, -box.halfHeight, box.halfWidth, box.halfHeight});
  }

  inline bool overlaps(const WorldCircle& circle, const WorldCapsule& capsule) {
    const float radiusSum = circle.radius + capsule.radius;
    return detail::pointSegmentDistanceSquared(circle.centerX, circle.centerY, capsule.startX, capsule.startY, capsule.endX,
                                               capsule.endY)
      <= radiusSum * radiusSum;
  }

  inline bool overlaps(const WorldCapsule& first, const WorldCapsule& second) {
    const float radiusSum = first.radius + second.radius;
    return detail::segmentSegmentDistanceSquared(first.startX, first.startY, first.endX, first.endY, second.startX, second.startY,
                                                 second.endX, second.endY)
      <= radiusSum * radiusSum;
  }

  constexpr bool overlaps(const Aabb& box, const WorldCircle& circle) {
    return overlaps(circle, box);
  }

  inline bool overlaps(const Obb& box, const WorldCircle& circle) {
    return overlaps(circle, box);
  }

  inline bool overlaps(const WorldCapsule& capsule, const WorldCircle& circle) {
    return overlaps(circle, capsule);
  }

  constexpr bool overlaps(const Aabb& first, const Aabb& second) {
    return first.minX <= second.maxX && second.minX <= first.maxX && first.minY <= second.maxY && second.minY <= first.maxY;
  }

  inline bool overlaps(const Obb& first, const Obb& second) {
    return !detail::separatedOnAxis(first, second, first.cosine, first.sine) && !detail::separatedOnAxis(first, second, -first.sine, first.cosine) && !detail::separatedOnAxis(first, second, second.cosine, second.sine) && !detail::separatedOnAxis(first, second, -second.sine, second.cosine);
  }

  inline bool overlaps(const Aabb& first, const Obb& second) {
    return overlaps(detail::toObb(first), second);
  }

  inline bool overlaps(const WorldCapsule& capsule, const Aabb& box) {
    return detail::segmentAabbDistanceSquared(capsule.startX, capsule.startY, capsule.endX, capsule.endY, box) <= capsule.radius * capsule.radius;
  }

  inline bool overlaps(const WorldCapsule& capsule, const Obb& box) {
    const detail::LocalPoint start = detail::toObbLocal(box, capsule.startX, capsule.startY);
    const detail::LocalPoint end = detail::toObbLocal(box, capsule.endX, capsule.endY);

    return overlaps(WorldCapsule{start.x, start.y, end.x, end.y, capsule.radius},
                    Aabb{-box.halfWidth, -box.halfHeight, box.halfWidth, box.halfHeight});
  }

  inline bool overlaps(const Obb& first, const Aabb& second) {
    return overlaps(second, first);
  }

  inline bool overlaps(const Aabb& box, const WorldCapsule& capsule) {
    return overlaps(capsule, box);
  }

  inline bool overlaps(const Obb& box, const WorldCapsule& capsule) {
    return overlaps(capsule, box);
  }

  inline std::optional<RayHit> raycast(const Ray& ray, float maxDistance, const WorldCircle& circle) {
    detail::checkRayArguments(ray, maxDistance);

    if (contains(circle, ray.originX, ray.originY)) {
      return std::nullopt;
    }

    return detail::raycastCircle(ray, maxDistance, circle);
  }

  inline std::optional<RayHit> raycast(const Ray& ray, float maxDistance, const Aabb& box) {
    detail::checkRayArguments(ray, maxDistance);

    if (contains(box, ray.originX, ray.originY)) {
      return std::nullopt;
    }

    const std::optional<detail::SlabHit> hit = detail::raycastSlabs(ray.originX, ray.originY, ray.directionX, ray.directionY, box, maxDistance);

    if (!hit) {
      return std::nullopt;
    }

    return RayHit{hit->distance, hit->normalX, hit->normalY};
  }

  inline std::optional<RayHit> raycast(const Ray& ray, float maxDistance, const Obb& box) {
    detail::checkRayArguments(ray, maxDistance);

    if (contains(box, ray.originX, ray.originY)) {
      return std::nullopt;
    }

    const std::optional<detail::SlabHit> hit = detail::raycastObb(ray, maxDistance, box);

    if (!hit) {
      return std::nullopt;
    }

    return RayHit{hit->distance, hit->normalX, hit->normalY};
  }

  inline std::optional<RayHit> raycast(const Ray& ray, float maxDistance, const WorldCapsule& capsule) {
    detail::checkRayArguments(ray, maxDistance);

    if (contains(capsule, ray.originX, ray.originY)) {
      return std::nullopt;
    }

    std::optional<RayHit> nearest = detail::raycastCircle(ray, maxDistance, WorldCircle{capsule.startX, capsule.startY, capsule.radius});
    const std::optional<RayHit> endHit = detail::raycastCircle(ray, maxDistance, WorldCircle{capsule.endX, capsule.endY, capsule.radius});

    if (endHit && (!nearest || endHit->distance < nearest->distance)) {
      nearest = endHit;
    }

    const float segmentX = capsule.endX - capsule.startX;
    const float segmentY = capsule.endY - capsule.startY;
    const float length = std::sqrt(segmentX * segmentX + segmentY * segmentY);

    if (length > 0.0f) {
      const Obb body{(capsule.startX + capsule.endX) / 2, (capsule.startY + capsule.endY) / 2, length / 2, capsule.radius, segmentX / length, segmentY / length};
      const std::optional<detail::SlabHit> sideHit = detail::raycastObb(ray, maxDistance, body);

      const bool isNearestSideHit = sideHit && !sideHit->alongX && (!nearest || sideHit->distance < nearest->distance);

      if (isNearestSideHit) {
        nearest = RayHit{sideHit->distance, sideHit->normalX, sideHit->normalY};
      }
    }

    return nearest;
  }

}
