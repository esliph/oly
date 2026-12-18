#include "response.hpp"

#include <algorithm>
#include <optional>

#include "oly/shapes2d/penetration.hpp"

namespace oly::physics2d {
  namespace {
    // 16 = response_steps "a crowd does not push a body into a wall it touches" (8 bodies driven into one pinned to a wall):
    // 4 and 8 passes let a follower cross the centre of the pinned body and push it off the wall, 10 failed once, 12 passed
    // (measured 2026-12-15). Each pass halves a pair's overlap, and a pass that corrects nothing ends the loop.
    constexpr uint32_t PassCount = 16;

    shapes2d::WorldCircle translated(const shapes2d::WorldCircle& shape, float x, float y) {
      return shapes2d::WorldCircle{shape.centerX + x, shape.centerY + y, shape.radius};
    }

    shapes2d::Obb translated(const shapes2d::Obb& shape, float x, float y) {
      return shapes2d::Obb{shape.centerX + x, shape.centerY + y, shape.halfWidth, shape.halfHeight, shape.cosine, shape.sine};
    }

    shapes2d::WorldCapsule translated(const shapes2d::WorldCapsule& shape, float x, float y) {
      return shapes2d::WorldCapsule{shape.startX + x, shape.startY + y, shape.endX + x, shape.endY + y, shape.radius};
    }

    // shapes2d has one overload per unordered kind pair, so the other order swaps the shapes and flips the normal.
    template <class First, class Second>
    std::optional<shapes2d::Penetration> penetrationOrdered(const First& first, const Second& second) {
      if constexpr (requires { shapes2d::penetration(first, second); }) {
        return shapes2d::penetration(first, second);
      } else {
        std::optional<shapes2d::Penetration> swapped = shapes2d::penetration(second, first);

        if (swapped) {
          swapped->normalX = -swapped->normalX;
          swapped->normalY = -swapped->normalY;
        }

        return swapped;
      }
    }

    std::optional<shapes2d::Penetration> penetrationBetween(const ColliderSet& colliders, uint32_t first, uint32_t second, const ResponseScratch& scratch) {
      std::optional<shapes2d::Penetration> result;

      shapeOf(colliders, first, [&](const auto& firstShape) {
        shapeOf(colliders, second, [&](const auto& secondShape) {
          result = penetrationOrdered(translated(firstShape, scratch.displacementX[first], scratch.displacementY[first]),
                                      translated(secondShape, scratch.displacementX[second], scratch.displacementY[second]));
        });
      });

      return result;
    }

    bool correctBodyPair(const ColliderSet& colliders, float slop, ResponseScratch& scratch, const SolidPair& pair) {
      const std::optional<shapes2d::Penetration> found = penetrationBetween(colliders, pair.first, pair.second, scratch);

      if (!found || found->depth <= slop) {
        return false;
      }

      const float half = (found->depth - slop) / 2;
      const float normalX = found->normalX;
      const float normalY = found->normalY;

      scratch.displacementX[pair.first] -= normalX * half;
      scratch.displacementY[pair.first] -= normalY * half;
      scratch.displacementX[pair.second] += normalX * half;
      scratch.displacementY[pair.second] += normalY * half;

      const float firstSpeed = scratch.velocityX[pair.first] * normalX + scratch.velocityY[pair.first] * normalY;
      const float secondSpeed = scratch.velocityX[pair.second] * normalX + scratch.velocityY[pair.second] * normalY;

      if (firstSpeed - secondSpeed > 0.0f) {
        const float average = (firstSpeed + secondSpeed) / 2;

        scratch.velocityX[pair.first] += normalX * (average - firstSpeed);
        scratch.velocityY[pair.first] += normalY * (average - firstSpeed);
        scratch.velocityX[pair.second] += normalX * (average - secondSpeed);
        scratch.velocityY[pair.second] += normalY * (average - secondSpeed);
      }

      return true;
    }

    bool correctBlockedPair(const ColliderSet& colliders, float slop, ResponseScratch& scratch, const SolidPair& pair) {
      const std::optional<shapes2d::Penetration> found = penetrationBetween(colliders, pair.first, pair.second, scratch);

      if (!found || found->depth <= slop) {
        return false;
      }

      const float correction = found->depth - slop;
      const float intoX = found->normalX;
      const float intoY = found->normalY;

      scratch.displacementX[pair.first] -= intoX * correction;
      scratch.displacementY[pair.first] -= intoY * correction;

      const float speed = scratch.velocityX[pair.first] * intoX + scratch.velocityY[pair.first] * intoY;

      if (speed > 0.0f) {
        scratch.velocityX[pair.first] -= intoX * speed;
        scratch.velocityY[pair.first] -= intoY * speed;
      }

      return true;
    }

    // A total order, so the sort gives the same result on any run and allocates nothing.
    void rankBlockedPairs(const ColliderSet& colliders, float slop, ResponseScratch& scratch) {
      scratch.deepestFirst.clear();

      for (uint32_t index = 0; index < scratch.blockedPairs.size(); ++index) {
        const SolidPair& pair = scratch.blockedPairs[index];
        const std::optional<shapes2d::Penetration> found = penetrationBetween(colliders, pair.first, pair.second, scratch);

        if (found && found->depth > slop) {
          scratch.deepestFirst.push_back(PairDepth{found->depth, index});
        }
      }

      std::sort(scratch.deepestFirst.begin(), scratch.deepestFirst.end(), [](const PairDepth& pair, const PairDepth& other) static {
        return pair.depth != other.depth ? pair.depth > other.depth : pair.pair < other.pair;
      });
    }
  }

  void resolvePairs(const ColliderSet& colliders, float slop, ResponseScratch& scratch) {
    for (uint32_t pass = 0; pass < PassCount; ++pass) {
      bool corrected = false;

      for (const SolidPair& pair : scratch.bodyPairs) {
        corrected |= correctBodyPair(colliders, slop, scratch, pair);
      }

      rankBlockedPairs(colliders, slop, scratch);

      for (const PairDepth& entry : scratch.deepestFirst) {
        corrected |= correctBlockedPair(colliders, slop, scratch, scratch.blockedPairs[entry.pair]);
      }

      if (!corrected) {
        break;
      }
    }
  }
}
