#include "collider_index.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <limits>

#include "oly/core/assert.hpp"
#include "oly/shapes2d/geometry.hpp"

namespace oly::physics2d {
  namespace {
    template <class Visit>
    void shapeOf(const ColliderSet& colliders, uint32_t collider, Visit&& visit) {
      const uint32_t shapeIndex = colliders.shapeIndices[collider];

      switch (colliders.kinds[collider]) {
        case ShapeKind::Circle:
          visit(colliders.circles[shapeIndex]);
          break;
        case ShapeKind::Box:
          visit(colliders.boxes[shapeIndex]);
          break;
        case ShapeKind::Capsule:
          visit(colliders.capsules[shapeIndex]);
          break;
      }
    }

    struct NearestHit {
      uint32_t collider;
      shapes2d::RayHit hit;
    };

    // Float hits and slabs lose precision at the scale of the coordinates, so the walk and the box tests widen by this slack
    // along the ray; what it adds cannot change the answer, because the shape test stays exact. It does not widen across the
    // ray: on an axis with a shallow or zero direction, a graze of less than one ulp may still be dropped.
    double roundingSlack(const shapes2d::Ray& ray, double distance) {
      return 8.0 * FLT_EPSILON * (std::abs(static_cast<double>(ray.originX)) + std::abs(static_cast<double>(ray.originY)) + distance);
    }

    // Unlike shapes2d::raycast, an origin inside the box counts: the box only bounds what the ray may meet.
    std::optional<float> rayEntryIntoBox(const shapes2d::Ray& ray, float maxDistance, const shapes2d::Aabb& box) {
      float entryX = 0.0f;
      float exitX = 0.0f;
      float entryY = 0.0f;
      float exitY = 0.0f;

      if (!shapes2d::detail::slabInterval(ray.originX, ray.directionX, box.minX, box.maxX, entryX, exitX) || !shapes2d::detail::slabInterval(ray.originY, ray.directionY, box.minY, box.maxY, entryY, exitY)) {
        return std::nullopt;
      }

      const float entry = std::max({0.0f, entryX, entryY});
      const float exit = std::min({maxDistance, exitX, exitY});

      // The slack comes from the exit, which maxDistance bounds: an entry that overflowed to infinity must not accept itself.
      if (entry > exit + roundingSlack(ray, std::max(exit, 0.0f))) {
        return std::nullopt;
      }

      return entry;
    }

    double distanceToCellBoundary(int32_t cell, double cellSize, double origin, double direction) {
      if (direction == 0.0) {
        return std::numeric_limits<double>::infinity();
      }

      return ((static_cast<double>(cell) + (direction > 0.0 ? 1.0 : 0.0)) * cellSize - origin) / direction;
    }

    double distanceToExitEdge(float minimum, float maximum, double origin, double direction) {
      if (direction == 0.0) {
        return std::numeric_limits<double>::infinity();
      }

      return ((direction > 0.0 ? maximum : minimum) - origin) / direction;
    }

    int32_t clampedCell(double coordinate, double cellSize, int32_t minimum, int32_t maximum) {
      OLY_ASSERT(std::isfinite(coordinate), "ColliderIndex::raycast: the walk starts at a coordinate that is not finite");

      return static_cast<int32_t>(std::clamp(std::floor(coordinate / cellSize), static_cast<double>(minimum), static_cast<double>(maximum)));
    }

    // Amanatides-Woo walk over the cells of the binned bounds the ray crosses from entry, in order, plus the cells around a
    // corner the ray passes within the slack. visitCell(cellX, cellY) visits a cell; the walk stops once nearestDistance()
    // lies before the exit of the current cell, or the exit lies past maxDistance and the bounds. Returns false when it gave
    // up: past one cell per binned entry a scan of every collider is cheaper, and one stray collider can stretch the bounds
    // over millions of empty cells.
    template <class VisitCell, class NearestDistance>
    bool walkCells(const UniformGrid& grid, const shapes2d::Aabb& bounds, const shapes2d::Ray& ray, float entry, float maxDistance, VisitCell&& visitCell, NearestDistance&& nearestDistance) {
      const CellRange range = *grid.cellsCovering(bounds);
      const double cellSize = grid.cellSize();
      const double originX = ray.originX;
      const double originY = ray.originY;
      const double directionX = ray.directionX;
      const double directionY = ray.directionY;
      const double end = std::min({static_cast<double>(maxDistance), distanceToExitEdge(bounds.minX, bounds.maxX, originX, directionX), distanceToExitEdge(bounds.minY, bounds.maxY, originY, directionY)});
      const double start = std::max(entry - roundingSlack(ray, entry), 0.0);
      const int32_t stepX = directionX > 0.0 ? 1 : -1;
      const int32_t stepY = directionY > 0.0 ? 1 : -1;
      int32_t cellX = clampedCell(originX + directionX * start, cellSize, range.minX, range.maxX);
      int32_t cellY = clampedCell(originY + directionY * start, cellSize, range.minY, range.maxY);
      uint32_t visitedCellCount = 0;

      while (cellX >= range.minX && cellX <= range.maxX && cellY >= range.minY && cellY <= range.maxY) {
        if (visitedCellCount == grid.binnedEntryCount()) {
          return false;
        }

        visitCell(cellX, cellY);
        ++visitedCellCount;

        const double tMaxX = distanceToCellBoundary(cellX, cellSize, originX, directionX);
        const double tMaxY = distanceToCellBoundary(cellY, cellSize, originY, directionY);
        const double cellExit = std::min(tMaxX, tMaxY);
        const double slack = roundingSlack(ray, cellExit);

        // A hit at the exit, within the slack, may tie with one met only in the next cell.
        if (nearestDistance() < cellExit - slack || cellExit > end + slack) {
          return true;
        }

        const bool stepsX = tMaxX <= tMaxY;

        // Near a corner the ray may cross either neighbour first, so the one the step skips is visited too.
        if (std::abs(tMaxX - tMaxY) <= slack) {
          visitCell(stepsX ? cellX : cellX + stepX, stepsX ? cellY + stepY : cellY);
        }

        if (stepsX) {
          cellX += stepX;
        } else {
          cellY += stepY;
        }
      }

      return true;
    }

    template <class Shape>
    void appendOverlapping(const detail::ColliderIndexState& state, const Shape& shape, uint32_t mask, std::vector<ecs::Entity>& out) {
      const shapes2d::Aabb bounds = shapes2d::bounds(shape);

      OLY_ASSERT(std::isfinite(bounds.minX) && std::isfinite(bounds.minY) && std::isfinite(bounds.maxX) && std::isfinite(bounds.maxY),
                 "ColliderIndex::overlapping: the bounds of the shape are not finite");

      const ColliderSet& colliders = state.colliders;

      const auto accepts = [&](uint32_t collider) {
        return (colliders.layers[collider] & mask) != 0 && bounds.minX <= colliders.maxX[collider] && colliders.minX[collider] <= bounds.maxX && bounds.minY <= colliders.maxY[collider] && colliders.minY[collider] <= bounds.maxY;
      };

      const auto collectExact = [&](uint32_t collider) {
        shapeOf(colliders, collider, [&](const auto& colliderShape) {
          if (shapes2d::overlaps(shape, colliderShape)) {
            out.push_back(colliders.entities[collider]);
          }
        });
      };

      const std::optional<CellRange> cells = state.grid.cellsCovering(bounds);

      if (cells) {
        const uint64_t cellCount = (static_cast<uint64_t>(static_cast<int64_t>(cells->maxX) - cells->minX) + 1) * (static_cast<uint64_t>(static_cast<int64_t>(cells->maxY) - cells->minY) + 1);

        if (cellCount > state.grid.binnedEntryCount()) {
          for (uint32_t collider = 0; collider < colliders.size(); ++collider) {
            if (accepts(collider)) {
              collectExact(collider);
            }
          }

          return;
        }

        for (int32_t cellY = cells->minY; cellY <= cells->maxY; ++cellY) {
          for (int32_t cellX = cells->minX; cellX <= cells->maxX; ++cellX) {
            state.grid.forEachInCell(cellX, cellY, [&](uint32_t collider) {
              if (!accepts(collider)) {
                return;
              }

              if (state.grid.cellOf(std::max(bounds.minX, colliders.minX[collider])) == cellX && state.grid.cellOf(std::max(bounds.minY, colliders.minY[collider])) == cellY) {
                collectExact(collider);
              }
            });
          }
        }
      }

      for (const uint32_t collider : state.grid.largeColliders()) {
        if (accepts(collider)) {
          collectExact(collider);
        }
      }
    }
  }

  ColliderIndex::ColliderIndex()
    : state_(std::make_unique<detail::ColliderIndexState>()) {}

  ColliderIndex::ColliderIndex(ColliderIndex&&) noexcept = default;

  ColliderIndex& ColliderIndex::operator=(ColliderIndex&&) noexcept = default;

  ColliderIndex::~ColliderIndex() = default;

  std::optional<RaycastHit> ColliderIndex::raycast(const shapes2d::Ray& ray, float maxDistance, uint32_t mask) const {
    [[maybe_unused]] const float lengthSquared = ray.directionX * ray.directionX + ray.directionY * ray.directionY;
    OLY_ASSERT(std::abs(lengthSquared - 1.0f) <= 1.0e-4f, "ColliderIndex::raycast: shapes2d::Ray direction length=%g is not 1", static_cast<double>(std::sqrt(lengthSquared)));
    OLY_ASSERT(std::isfinite(maxDistance) && maxDistance >= 0.0f, "ColliderIndex::raycast: maxDistance=%g must be finite and >= 0", static_cast<double>(maxDistance));
    OLY_ASSERT(std::isfinite(ray.originX) && std::isfinite(ray.originY), "ColliderIndex::raycast: shapes2d::Ray origin x=%g y=%g is not finite", static_cast<double>(ray.originX), static_cast<double>(ray.originY));

    const detail::ColliderIndexState& state = detail::ColliderIndexAccess::state(*this);
    const ColliderSet& colliders = state.colliders;
    std::optional<NearestHit> nearest;

    const auto consider = [&](uint32_t collider) {
      if ((colliders.layers[collider] & mask) == 0) {
        return;
      }

      // Against maxDistance, not the nearest hit: the box entry rounds differently from the shape's, and could reject an exact tie.
      if (!rayEntryIntoBox(ray, maxDistance, shapes2d::Aabb{colliders.minX[collider], colliders.minY[collider], colliders.maxX[collider], colliders.maxY[collider]})) {
        return;
      }

      // An equal distance still comes back, so the entity key can break the tie.
      const float limit = nearest ? nearest->hit.distance : maxDistance;

      shapeOf(colliders, collider, [&](const auto& shape) {
        const std::optional<shapes2d::RayHit> hit = shapes2d::raycast(ray, limit, shape);

        if (!hit) {
          return;
        }

        if (!nearest || hit->distance < nearest->hit.distance || entityKey(colliders.entities[collider]) < entityKey(colliders.entities[nearest->collider])) {
          nearest = NearestHit{collider, *hit};
        }
      });
    };

    const std::optional<shapes2d::Aabb> binnedBounds = state.grid.binnedBounds();
    const std::optional<float> entry = binnedBounds ? rayEntryIntoBox(ray, maxDistance, *binnedBounds) : std::nullopt;
    bool walkedToTheEnd = true;

    if (entry) {
      const auto visitCell = [&](int32_t cellX, int32_t cellY) {
        state.grid.forEachInCell(cellX, cellY, consider);
      };

      const auto nearestDistance = [&] {
        return nearest ? static_cast<double>(nearest->hit.distance) : std::numeric_limits<double>::infinity();
      };

      walkedToTheEnd = walkCells(state.grid, *binnedBounds, ray, *entry, maxDistance, visitCell, nearestDistance);
    }

    if (walkedToTheEnd) {
      for (const uint32_t collider : state.grid.largeColliders()) {
        consider(collider);
      }
    } else {
      for (uint32_t collider = 0; collider < colliders.size(); ++collider) {
        consider(collider);
      }
    }

    if (!nearest) {
      return std::nullopt;
    }

    return RaycastHit{colliders.entities[nearest->collider], nearest->hit.distance, nearest->hit.normalX, nearest->hit.normalY};
  }

  void ColliderIndex::overlapping(const shapes2d::WorldCircle& circle, uint32_t mask, std::vector<ecs::Entity>& out) const {
    appendOverlapping(detail::ColliderIndexAccess::state(*this), circle, mask, out);
  }

  void ColliderIndex::overlapping(const shapes2d::Aabb& box, uint32_t mask, std::vector<ecs::Entity>& out) const {
    appendOverlapping(detail::ColliderIndexAccess::state(*this), box, mask, out);
  }

  void ColliderIndex::overlapping(const shapes2d::Obb& box, uint32_t mask, std::vector<ecs::Entity>& out) const {
    appendOverlapping(detail::ColliderIndexAccess::state(*this), box, mask, out);
  }

  void ColliderIndex::overlapping(const shapes2d::WorldCapsule& capsule, uint32_t mask, std::vector<ecs::Entity>& out) const {
    // bounds() drops a NaN end, because std::min and std::max return the other one.
    OLY_ASSERT(std::isfinite(capsule.startX) && std::isfinite(capsule.startY) && std::isfinite(capsule.endX) && std::isfinite(capsule.endY) && std::isfinite(capsule.radius),
               "ColliderIndex::overlapping: shapes2d::WorldCapsule start=(%g, %g) end=(%g, %g) radius=%g is not finite", static_cast<double>(capsule.startX), static_cast<double>(capsule.startY), static_cast<double>(capsule.endX), static_cast<double>(capsule.endY), static_cast<double>(capsule.radius));

    appendOverlapping(detail::ColliderIndexAccess::state(*this), capsule, mask, out);
  }

  void ColliderIndex::containing(float x, float y, uint32_t mask, std::vector<ecs::Entity>& out) const {
    OLY_ASSERT(std::isfinite(x) && std::isfinite(y), "ColliderIndex::containing: point x=%g y=%g is not finite", static_cast<double>(x), static_cast<double>(y));

    const detail::ColliderIndexState& state = detail::ColliderIndexAccess::state(*this);

    const auto collect = [&](uint32_t collider) {
      if ((state.colliders.layers[collider] & mask) == 0) {
        return;
      }

      shapeOf(state.colliders, collider, [&](const auto& shape) {
        if (shapes2d::contains(shape, x, y)) {
          out.push_back(state.colliders.entities[collider]);
        }
      });
    };

    if (const std::optional<CellRange> cells = state.grid.cellsCovering(shapes2d::Aabb{x, y, x, y})) {
      state.grid.forEachInCell(cells->minX, cells->minY, collect);
    }

    for (const uint32_t collider : state.grid.largeColliders()) {
      collect(collider);
    }
  }
}
