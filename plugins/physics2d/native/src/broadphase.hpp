#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "collider_set.hpp"
#include "oly/shapes2d/schema.generated.hpp"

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
    return table[std::to_underlying(first)][std::to_underlying(second)];
  }

  struct CellRange {
    int32_t minX;
    int32_t minY;
    int32_t maxX;
    int32_t maxY;
  };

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
    double cellSize_ = 1.0;
    uint32_t bucketMask_ = 0;
    bool hasBinned_ = false;
    float binnedMinX_ = 0.0f;
    float binnedMinY_ = 0.0f;
    float binnedMaxX_ = 0.0f;
    float binnedMaxY_ = 0.0f;

   public:
    // Bins the colliders for the queries. cellSize > 0 and finite.
    void build(const ColliderSet& colliders, float cellSize);

    // Builds, then reports every unordered pair whose AABBs touch (inclusive) and whose masks accept each other, once. cellSize > 0 and finite.
    void findCandidates(const ColliderSet& colliders, float cellSize, CandidateLists& candidates);

    double cellSize() const noexcept {
      return cellSize_;
    }

    int32_t cellOf(float coordinate) const noexcept {
      return static_cast<int32_t>(std::floor(coordinate / cellSize_));
    }

    // The box clipped to the binned AABB, so every cell is one the binning accepted.
    std::optional<CellRange> cellsCovering(const shapes2d::Aabb& box) const {
      if (!hasBinned_) {
        return std::nullopt;
      }

      const float minX = std::max(box.minX, binnedMinX_);
      const float minY = std::max(box.minY, binnedMinY_);
      const float maxX = std::min(box.maxX, binnedMaxX_);
      const float maxY = std::min(box.maxY, binnedMaxY_);

      if (!(minX <= maxX && minY <= maxY)) {
        return std::nullopt;
      }

      return CellRange{cellOf(minX), cellOf(minY), cellOf(maxX), cellOf(maxY)};
    }

    std::optional<shapes2d::Aabb> binnedBounds() const noexcept {
      if (!hasBinned_) {
        return std::nullopt;
      }

      return shapes2d::Aabb{binnedMinX_, binnedMinY_, binnedMaxX_, binnedMaxY_};
    }

    uint32_t binnedEntryCount() const noexcept {
      return static_cast<uint32_t>(entries_.size());
    }

    std::span<const uint32_t> largeColliders() const noexcept {
      return largeColliders_;
    }

    template <class Visit>
    void forEachInCell(int32_t cellX, int32_t cellY, Visit&& visit) const {
      if (bucketStarts_.empty()) {
        return;
      }

      const uint32_t bucket = bucketOf(cellX, cellY, bucketMask_);

      for (uint32_t position = bucketStarts_[bucket]; position < bucketStarts_[bucket + 1]; ++position) {
        const Entry& entry = sortedEntries_[position];

        if (entry.cellX == cellX && entry.cellY == cellY) {
          visit(entry.collider);
        }
      }
    }

   private:
    static uint32_t bucketOf(int32_t cellX, int32_t cellY, uint32_t bucketMask) {
      uint32_t hash = static_cast<uint32_t>(cellX) * 0x9E3779B1u ^ static_cast<uint32_t>(cellY) * 0x85EBCA77u;

      hash ^= hash >> 15;
      hash *= 0x2C1B3C6Du;
      hash ^= hash >> 12;

      return hash & bucketMask;
    }

    void collectEntries(const ColliderSet& colliders);
    void binBounds(const ColliderSet& colliders, uint32_t collider);
    void sortIntoBuckets();
    void reportGridPairs(const ColliderSet& colliders, CandidateLists& candidates) const;
    void reportLargePairs(const ColliderSet& colliders, CandidateLists& candidates) const;
  };

}
