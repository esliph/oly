#pragma once

#include <cstdint>
#include <vector>

#include "collider_set.hpp"
#include "oly/ecs/entity.hpp"

namespace oly::physics2d {

  struct SolidPair {
    uint32_t first;
    uint32_t second;
  };

  // Child is a blocker with a Parent, the only one that can share a hierarchy with a movable side.
  enum class ColliderRole : uint8_t { Unknown,
                                      Movable,
                                      Blocker,
                                      Child,
                                      Sensor };

  struct PairDepth {
    float depth;
    uint32_t pair; // index in blockedPairs
  };

  struct ResponseScratch {
    std::vector<ColliderRole> roles; // per collider, Unknown until a pair needs it
    std::vector<float> displacementX, displacementY;
    std::vector<float> velocityX, velocityY;
    std::vector<uint32_t> movers; // the movable colliders of the solid pairs, once each
    std::vector<SolidPair> bodyPairs; // both sides move
    std::vector<SolidPair> blockedPairs; // first moves, second does not
    std::vector<PairDepth> deepestFirst;
    std::vector<ecs::Entity> corrected; // moved in this step
  };

  // The displacement and velocity vectors hold one entry per collider, with the velocity of each mover filled in.
  void resolvePairs(const ColliderSet& colliders, float slop, ResponseScratch& scratch);

}
