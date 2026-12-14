#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "collider_set.hpp"

namespace oly::physics2d {
  inline constexpr uint32_t KindPairCount = 6;
  inline constexpr uint32_t MaxCellsPerCollider = 64;

  struct CandidatePair {
    uint32_t first;
    uint32_t second;
  };

  // byKindPair[kindPairIndex(a, b)]: (circle, circle), (circle, box), (circle, capsule), (box, box), (box, capsule), (capsule, capsule).
  struct CandidateLists {
    std::array<std::vector<CandidatePair>, KindPairCount> byKindPair;

    void clear() noexcept {
      for (std::vector<CandidatePair>& candidates : byKindPair) {
        candidates.clear();
      }
    }
  };

  constexpr uint32_t kindPairIndex(ShapeKind first, ShapeKind second) noexcept {
    constexpr uint32_t table[3][3] = {{0, 1, 2}, {1, 3, 4}, {2, 4, 5}};

    return table[static_cast<uint32_t>(first)][static_cast<uint32_t>(second)];
  }

  class UniformGrid {
   private:
    struct Entry {
      int32_t cellX;
      int32_t cellY;
      uint32_t collider;
    };

    std::vector<Entry> entries_;
    std::vector<Entry> sortedEntries_;
    std::vector<uint32_t> bucketStarts_;
    std::vector<uint32_t> bucketCursors_;
    std::vector<uint32_t> largeColliders_;
    std::vector<uint8_t> isLarge_;

   public:
    // Every unordered pair whose AABBs touch (inclusive) and whose masks accept each other, once. cellSize > 0 and finite.
    void findCandidates(const ColliderSet& colliders, float cellSize, CandidateLists& candidates);

   private:
    void collectEntries(const ColliderSet& colliders, double cellSize);
    void sortIntoBuckets();
    void reportGridPairs(const ColliderSet& colliders, double cellSize, CandidateLists& candidates) const;
    void reportLargePairs(const ColliderSet& colliders, CandidateLists& candidates) const;
  };
}
