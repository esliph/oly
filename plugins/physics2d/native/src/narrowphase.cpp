#include "narrowphase.hpp"

#include <span>
#include <utility>

#include "oly/shapes2d/geometry.hpp"

namespace oly::physics2d {

  namespace {

    template <class FirstShape, class SecondShape>
    void collectKindPair(std::span<const FirstShape> firstShapes, std::span<const SecondShape> secondShapes, std::span<const CandidatePair> candidates, const ColliderSet& colliders, std::vector<TouchingPair>& touching) {
      for (const CandidatePair& candidate : candidates) {
        const FirstShape& firstShape = firstShapes[colliders.shapeIndices[candidate.first]];
        const SecondShape& secondShape = secondShapes[colliders.shapeIndices[candidate.second]];

        if (!shapes2d::overlaps(firstShape, secondShape)) {
          continue;
        }

        TouchingPair pair{ContactPair{colliders.entities[candidate.first], colliders.entities[candidate.second]}, candidate.first, candidate.second};

        if (entityKey(pair.pair.second) < entityKey(pair.pair.first)) {
          std::swap(pair.pair.first, pair.pair.second);
          std::swap(pair.first, pair.second);
        }

        touching.push_back(pair);
      }
    }

  }

  void collectTouching(const ColliderSet& colliders, const CandidateLists& candidates, std::vector<TouchingPair>& touching) {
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
