#include "narrowphase.hpp"

#include <span>
#include <utility>

#include "oly/shapes2d/geometry.hpp"

namespace oly::physics2d {
  namespace {
    template <class FirstShape, class SecondShape>
    void collectKindPair(std::span<const FirstShape> firstShapes, std::span<const SecondShape> secondShapes, std::span<const CandidatePair> candidates, const ColliderSet& colliders, std::vector<ContactPair>& touching) {
      for (const CandidatePair& candidate : candidates) {
        const FirstShape& firstShape = firstShapes[colliders.shapeIndices[candidate.first]];
        const SecondShape& secondShape = secondShapes[colliders.shapeIndices[candidate.second]];

        if (!shapes2d::overlaps(firstShape, secondShape)) {
          continue;
        }

        ecs::Entity first = colliders.entities[candidate.first];
        ecs::Entity second = colliders.entities[candidate.second];

        if (entityKey(second) < entityKey(first)) {
          std::swap(first, second);
        }

        touching.push_back(ContactPair{first, second});
      }
    }
  }

  void collectTouching(const ColliderSet& colliders, const CandidateLists& candidates, std::vector<ContactPair>& touching) {
    const std::span<const shapes2d::WorldCircle> circles = colliders.circles;
    const std::span<const shapes2d::Obb> boxes = colliders.boxes;
    const std::span<const shapes2d::WorldCapsule> capsules = colliders.capsules;

    collectKindPair(circles, circles, candidates.byKindPair[0], colliders, touching);
    collectKindPair(circles, boxes, candidates.byKindPair[1], colliders, touching);
    collectKindPair(circles, capsules, candidates.byKindPair[2], colliders, touching);
    collectKindPair(boxes, boxes, candidates.byKindPair[3], colliders, touching);
    collectKindPair(boxes, capsules, candidates.byKindPair[4], colliders, touching);
    collectKindPair(capsules, capsules, candidates.byKindPair[5], colliders, touching);
  }
}
