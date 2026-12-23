#pragma once

#include <cstdint>
#include <vector>

#include "oly/ecs/entity.hpp"
#include "oly/physics2d/schema.generated.hpp"
#include "oly/shapes2d/schema.generated.hpp"

namespace oly::physics2d {

  constexpr uint64_t entityKey(ecs::Entity entity) noexcept {
    return (uint64_t(entity.index) << 32) | entity.generation;
  }

  enum class ShapeKind : uint8_t { Circle,
                                   Box,
                                   Capsule };

  // One collider per index, in gather order. shapeIndices[i] indexes circles, boxes or capsules by kinds[i].
  struct ColliderSet {
    std::vector<ecs::Entity> entities;
    std::vector<uint32_t> layers;
    std::vector<uint32_t> masks;
    std::vector<float> minX, minY, maxX, maxY;
    std::vector<ShapeKind> kinds;
    std::vector<uint32_t> shapeIndices;
    std::vector<shapes2d::WorldCircle> circles;
    std::vector<shapes2d::Obb> boxes;
    std::vector<shapes2d::WorldCapsule> capsules;

    void clear() noexcept {
      entities.clear();
      layers.clear();
      masks.clear();
      minX.clear();
      minY.clear();
      maxX.clear();
      maxY.clear();
      kinds.clear();
      shapeIndices.clear();
      circles.clear();
      boxes.clear();
      capsules.clear();
    }

    uint32_t size() const noexcept {
      return static_cast<uint32_t>(entities.size());
    }

    void add(ecs::Entity entity, const Collider& collider, const shapes2d::WorldCircle& shape, const shapes2d::Aabb& bounds) {
      addCommon(entity, collider, bounds, ShapeKind::Circle, static_cast<uint32_t>(circles.size()));
      circles.push_back(shape);
    }

    void add(ecs::Entity entity, const Collider& collider, const shapes2d::Obb& shape, const shapes2d::Aabb& bounds) {
      addCommon(entity, collider, bounds, ShapeKind::Box, static_cast<uint32_t>(boxes.size()));
      boxes.push_back(shape);
    }

    void add(ecs::Entity entity, const Collider& collider, const shapes2d::WorldCapsule& shape, const shapes2d::Aabb& bounds) {
      addCommon(entity, collider, bounds, ShapeKind::Capsule, static_cast<uint32_t>(capsules.size()));
      capsules.push_back(shape);
    }

   private:
    void addCommon(ecs::Entity entity, const Collider& collider, const shapes2d::Aabb& bounds, ShapeKind kind, uint32_t shapeIndex) {
      entities.push_back(entity);
      layers.push_back(collider.layer);
      masks.push_back(collider.mask);
      minX.push_back(bounds.minX);
      minY.push_back(bounds.minY);
      maxX.push_back(bounds.maxX);
      maxY.push_back(bounds.maxY);
      kinds.push_back(kind);
      shapeIndices.push_back(shapeIndex);
    }
  };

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
