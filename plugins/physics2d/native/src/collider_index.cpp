#include "collider_index.hpp"

#include <algorithm>
#include <cmath>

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

  std::optional<RaycastHit> ColliderIndex::raycast(const shapes2d::Ray&, float, uint32_t) const {
    OLY_ASSERT(false, "ColliderIndex::raycast: not built yet");

    return std::nullopt;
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
