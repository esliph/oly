#include "collider_index.hpp"

#include <algorithm>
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

    struct RayInterval {
      float start;
      float end;
    };

    struct NearestHit {
      uint32_t collider;
      shapes2d::RayHit hit;
    };

    // Unlike shapes2d::raycast, an origin inside the box counts: the box only bounds what the ray may meet.
    std::optional<RayInterval> rayThroughBox(const shapes2d::Ray& ray, float maxDistance, const shapes2d::Aabb& box) {
      float entryX = 0.0f;
      float exitX = 0.0f;
      float entryY = 0.0f;
      float exitY = 0.0f;

      if (!shapes2d::detail::slabInterval(ray.originX, ray.directionX, box.minX, box.maxX, entryX, exitX) || !shapes2d::detail::slabInterval(ray.originY, ray.directionY, box.minY, box.maxY, entryY, exitY)) {
        return std::nullopt;
      }

      const float start = std::max({0.0f, entryX, entryY});
      const float end = std::min({maxDistance, exitX, exitY});

      if (start > end) {
        return std::nullopt;
      }

      return RayInterval{start, end};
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

    // Amanatides-Woo walk over the cells of the binned bounds the ray crosses from start, in order. visitCell(cellX, cellY,
    // cellExit) returns true to stop. tMax and the end are computed in the same double arithmetic, never accumulated, so a
    // bounds edge on a grid line ties exactly and its last cell is still visited.
    template <class VisitCell>
    void walkCells(const UniformGrid& grid, const shapes2d::Aabb& bounds, const shapes2d::Ray& ray, float start, float maxDistance, VisitCell&& visitCell) {
      const CellRange range = *grid.cellsCovering(bounds);
      const double cellSize = grid.cellSize();
      const double originX = ray.originX;
      const double originY = ray.originY;
      const double directionX = ray.directionX;
      const double directionY = ray.directionY;
      const double end = std::min({static_cast<double>(maxDistance), distanceToExitEdge(bounds.minX, bounds.maxX, originX, directionX), distanceToExitEdge(bounds.minY, bounds.maxY, originY, directionY)});
      const int32_t stepX = directionX > 0.0 ? 1 : -1;
      const int32_t stepY = directionY > 0.0 ? 1 : -1;
      // Binning floors, so a collider touching a grid corner is binned above and to the right of it: on equal tMax the
      // positive axis steps first, which passes through that cell.
      const bool stepsXOnTie = directionX > 0.0 || directionY < 0.0;
      int32_t cellX = static_cast<int32_t>(std::clamp(std::floor((originX + directionX * start) / cellSize), static_cast<double>(range.minX), static_cast<double>(range.maxX)));
      int32_t cellY = static_cast<int32_t>(std::clamp(std::floor((originY + directionY * start) / cellSize), static_cast<double>(range.minY), static_cast<double>(range.maxY)));

      while (cellX >= range.minX && cellX <= range.maxX && cellY >= range.minY && cellY <= range.maxY) {
        const double tMaxX = distanceToCellBoundary(cellX, cellSize, originX, directionX);
        const double tMaxY = distanceToCellBoundary(cellY, cellSize, originY, directionY);
        const double cellExit = std::min(tMaxX, tMaxY);

        if (visitCell(cellX, cellY, cellExit) || cellExit > end) {
          return;
        }

        if (tMaxX < tMaxY || (tMaxX == tMaxY && stepsXOnTie)) {
          cellX += stepX;
        } else {
          cellY += stepY;
        }
      }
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
      if (!rayThroughBox(ray, maxDistance, shapes2d::Aabb{colliders.minX[collider], colliders.minY[collider], colliders.maxX[collider], colliders.maxY[collider]})) {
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
    const std::optional<RayInterval> interval = binnedBounds ? rayThroughBox(ray, maxDistance, *binnedBounds) : std::nullopt;

    if (interval) {
      walkCells(state.grid, *binnedBounds, ray, interval->start, maxDistance, [&](int32_t cellX, int32_t cellY, double cellExit) {
        state.grid.forEachInCell(cellX, cellY, consider);

        // Strict: a hit exactly at the exit may tie with one met only in the next cell.
        return nearest && nearest->hit.distance < cellExit;
      });
    }

    for (const uint32_t collider : state.grid.largeColliders()) {
      consider(collider);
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
