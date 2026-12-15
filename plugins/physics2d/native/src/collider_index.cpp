#include "collider_index.hpp"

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

  void ColliderIndex::overlapping(const shapes2d::WorldCircle&, uint32_t, std::vector<ecs::Entity>&) const {
    OLY_ASSERT(false, "ColliderIndex::overlapping: not built yet");
  }

  void ColliderIndex::overlapping(const shapes2d::Aabb&, uint32_t, std::vector<ecs::Entity>&) const {
    OLY_ASSERT(false, "ColliderIndex::overlapping: not built yet");
  }

  void ColliderIndex::overlapping(const shapes2d::Obb&, uint32_t, std::vector<ecs::Entity>&) const {
    OLY_ASSERT(false, "ColliderIndex::overlapping: not built yet");
  }

  void ColliderIndex::overlapping(const shapes2d::WorldCapsule&, uint32_t, std::vector<ecs::Entity>&) const {
    OLY_ASSERT(false, "ColliderIndex::overlapping: not built yet");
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
