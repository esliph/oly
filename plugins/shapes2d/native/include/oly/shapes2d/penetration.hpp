#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

#include "oly/shapes2d/geometry.hpp"
#include "oly/shapes2d/schema.generated.hpp"

namespace oly::shapes2d {

  namespace detail {

    // A point, a segment or a box, as a box with a possibly zero half extent. The axes are the ones that can limit a
    // translation: a segment has only its perpendicular, a point none.
    struct Core {
      float centerX;
      float centerY;
      float halfX;
      float halfY;
      float cosine;
      float sine;
      bool hasAxisX;
      bool hasAxisY;
    };

    struct Offset {
      float x;
      float y;
    };

    inline Core coreOf(const WorldCircle& circle) {
      return Core{circle.centerX, circle.centerY, 0.0f, 0.0f, 1.0f, 0.0f, false, false};
    }

    inline Core coreOf(const Obb& box) {
      return Core{box.centerX, box.centerY, box.halfWidth, box.halfHeight, box.cosine, box.sine, true, true};
    }

    inline Core coreOf(const WorldCapsule& capsule) {
      const float segmentX = capsule.endX - capsule.startX;
      const float segmentY = capsule.endY - capsule.startY;
      const float length = std::sqrt(segmentX * segmentX + segmentY * segmentY);
      const float centerX = (capsule.startX + capsule.endX) / 2;
      const float centerY = (capsule.startY + capsule.endY) / 2;

      if (length == 0.0f) {
        return Core{centerX, centerY, 0.0f, 0.0f, 1.0f, 0.0f, false, false};
      }

      return Core{centerX, centerY, length / 2, 0.0f, segmentX / length, segmentY / length, false, true};
    }

    inline float radiusOf(const WorldCircle& circle) {
      return circle.radius;
    }

    inline float radiusOf(const Obb&) {
      return 0.0f;
    }

    inline float radiusOf(const WorldCapsule& capsule) {
      return capsule.radius;
    }

    inline float reach(const Core& core, float axisX, float axisY) {
      return core.halfX * std::abs(core.cosine * axisX + core.sine * axisY) + core.halfY * std::abs(-core.sine * axisX + core.cosine * axisY);
    }

    inline Offset rotateToWorld(const Obb& box, const Offset& local) {
      return Offset{local.x * box.cosine - local.y * box.sine, local.x * box.sine + local.y * box.cosine};
    }

    inline Offset pointToSegment(float x, float y, float startX, float startY, float endX, float endY) {
      const float segmentX = endX - startX;
      const float segmentY = endY - startY;
      const float lengthSquared = segmentX * segmentX + segmentY * segmentY;
      float along = 0.0f;

      if (lengthSquared > 0.0f) {
        along = std::clamp(((x - startX) * segmentX + (y - startY) * segmentY) / lengthSquared, 0.0f, 1.0f);
      }

      return Offset{startX + along * segmentX - x, startY + along * segmentY - y};
    }

    inline Offset pointToLocalBox(float x, float y, const Obb& box) {
      return Offset{std::clamp(x, -box.halfWidth, box.halfWidth) - x, std::clamp(y, -box.halfHeight, box.halfHeight) - y};
    }

    inline float lengthSquared(const Offset& offset) {
      return offset.x * offset.x + offset.y * offset.y;
    }

    inline Offset nearest(const Offset& first, const Offset& second) {
      return lengthSquared(second) < lengthSquared(first) ? second : first;
    }

    inline Offset pointToObb(float x, float y, const Obb& box) {
      const LocalPoint local = toObbLocal(box, x, y);
      return rotateToWorld(box, pointToLocalBox(local.x, local.y, box));
    }

    inline Offset segmentToSegment(const WorldCapsule& first, const WorldCapsule& second) {
      if (segmentsCross(first.startX, first.startY, first.endX, first.endY, second.startX, second.startY, second.endX, second.endY)) {
        return Offset{0.0f, 0.0f};
      }

      const Offset startToSecond = pointToSegment(first.startX, first.startY, second.startX, second.startY, second.endX, second.endY);
      const Offset endToSecond = pointToSegment(first.endX, first.endY, second.startX, second.startY, second.endX, second.endY);
      const Offset secondStartToFirst = pointToSegment(second.startX, second.startY, first.startX, first.startY, first.endX, first.endY);
      const Offset secondEndToFirst = pointToSegment(second.endX, second.endY, first.startX, first.startY, first.endX, first.endY);

      const Offset fromFirstEnds = nearest(startToSecond, endToSecond);
      const Offset fromSecondEnds = nearest(Offset{-secondStartToFirst.x, -secondStartToFirst.y}, Offset{-secondEndToFirst.x, -secondEndToFirst.y});

      return nearest(fromFirstEnds, fromSecondEnds);
    }

    // From the segment to the box, in world axes.
    inline Offset segmentToObb(const WorldCapsule& capsule, const Obb& box) {
      const LocalPoint start = toObbLocal(box, capsule.startX, capsule.startY);
      const LocalPoint end = toObbLocal(box, capsule.endX, capsule.endY);
      const float width = box.halfWidth;
      const float height = box.halfHeight;

      const bool startInside = std::abs(start.x) <= width && std::abs(start.y) <= height;
      const bool endInside = std::abs(end.x) <= width && std::abs(end.y) <= height;
      const bool crossesEdge = segmentsCross(start.x, start.y, end.x, end.y, -width, -height, width, -height)
        || segmentsCross(start.x, start.y, end.x, end.y, width, -height, width, height)
        || segmentsCross(start.x, start.y, end.x, end.y, width, height, -width, height)
        || segmentsCross(start.x, start.y, end.x, end.y, -width, height, -width, -height);

      if (startInside || endInside || crossesEdge) {
        return Offset{0.0f, 0.0f};
      }

      Offset closest = nearest(pointToLocalBox(start.x, start.y, box), pointToLocalBox(end.x, end.y, box));

      for (const LocalPoint corner : {LocalPoint{-width, -height}, LocalPoint{width, -height}, LocalPoint{width, height}, LocalPoint{-width, height}}) {
        const Offset toCorner = pointToSegment(corner.x, corner.y, start.x, start.y, end.x, end.y);

        closest = nearest(closest, Offset{-toCorner.x, -toCorner.y});
      }

      return rotateToWorld(box, closest);
    }

    inline Penetration separatedCores(const Offset& offset, float radiusSum) {
      const float distance = std::sqrt(lengthSquared(offset));
      return Penetration{radiusSum - distance, offset.x / distance, offset.y / distance};
    }

    // The smallest overlap over the axes of both cores; on a tie the first axis wins, and a centre distance of 0 points to the positive side.
    inline Penetration crossingCores(const Core& first, const Core& second, float radiusSum) {
      const float centerOffsetX = second.centerX - first.centerX;
      const float centerOffsetY = second.centerY - first.centerY;
      Penetration best{std::numeric_limits<float>::infinity(), 1.0f, 0.0f};

      const auto consider = [&](float axisX, float axisY) {
        const float distance = centerOffsetX * axisX + centerOffsetY * axisY;
        const float depth = reach(first, axisX, axisY) + reach(second, axisX, axisY) - std::abs(distance) + radiusSum;

        if (depth < best.depth) {
          const float sign = distance >= 0.0f ? 1.0f : -1.0f;

          best = Penetration{depth, axisX * sign, axisY * sign};
        }
      };

      for (const Core* core : {&first, &second}) {
        if (core->hasAxisX) {
          consider(core->cosine, core->sine);
        }

        if (core->hasAxisY) {
          consider(-core->sine, core->cosine);
        }
      }

      if (best.depth == std::numeric_limits<float>::infinity()) {
        return Penetration{radiusSum, 1.0f, 0.0f};
      }

      return best;
    }

    inline std::optional<Penetration> penetrationOfCores(const Core& first, const Core& second, float radiusSum, const Offset& offset) {
      const Penetration result = lengthSquared(offset) > 0.0f ? separatedCores(offset, radiusSum) : crossingCores(first, second, radiusSum);

      if (result.depth < 0.0f) {
        return std::nullopt;
      }

      return result;
    }

  }

  inline std::optional<Penetration> penetration(const WorldCircle& first, const WorldCircle& second) {
    return detail::penetrationOfCores(detail::coreOf(first), detail::coreOf(second), first.radius + second.radius,
                                      detail::Offset{second.centerX - first.centerX, second.centerY - first.centerY});
  }

  inline std::optional<Penetration> penetration(const WorldCircle& circle, const Obb& box) {
    return detail::penetrationOfCores(detail::coreOf(circle), detail::coreOf(box), circle.radius,
                                      detail::pointToObb(circle.centerX, circle.centerY, box));
  }

  inline std::optional<Penetration> penetration(const WorldCircle& circle, const WorldCapsule& capsule) {
    return detail::penetrationOfCores(detail::coreOf(circle), detail::coreOf(capsule), circle.radius + capsule.radius,
                                      detail::pointToSegment(circle.centerX, circle.centerY, capsule.startX, capsule.startY, capsule.endX, capsule.endY));
  }

  inline std::optional<Penetration> penetration(const Obb& first, const Obb& second) {
    const Penetration result = detail::crossingCores(detail::coreOf(first), detail::coreOf(second), 0.0f);

    if (result.depth < 0.0f) {
      return std::nullopt;
    }

    return result;
  }

  inline std::optional<Penetration> penetration(const Obb& box, const WorldCapsule& capsule) {
    const detail::Offset toBox = detail::segmentToObb(capsule, box);
    return detail::penetrationOfCores(detail::coreOf(box), detail::coreOf(capsule), capsule.radius, detail::Offset{-toBox.x, -toBox.y});
  }

  inline std::optional<Penetration> penetration(const WorldCapsule& first, const WorldCapsule& second) {
    return detail::penetrationOfCores(detail::coreOf(first), detail::coreOf(second), first.radius + second.radius,
                                      detail::segmentToSegment(first, second));
  }

}
