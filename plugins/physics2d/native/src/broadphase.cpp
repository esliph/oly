#include "broadphase.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace oly::physics2d {

  namespace {

    // The cell coordinate must fit in int32_t with room to spare, so a collider beyond it takes the large list.
    constexpr double MaxCellCoordinate = 1073741824.0;
    constexpr uint32_t MinBucketCount = 64;

    bool aabbsTouch(const ColliderSet& colliders, uint32_t first, uint32_t second) {
      return colliders.minX[first] <= colliders.maxX[second] && colliders.minX[second] <= colliders.maxX[first] && colliders.minY[first] <= colliders.maxY[second] && colliders.minY[second] <= colliders.maxY[first];
    }

    bool masksAccept(const ColliderSet& colliders, uint32_t first, uint32_t second) {
      return (colliders.layers[first] & colliders.masks[second]) != 0 && (colliders.layers[second] & colliders.masks[first]) != 0;
    }

    void report(const ColliderSet& colliders, uint32_t first, uint32_t second, CandidateLists& candidates) {
      const bool swapped = colliders.kinds[second] < colliders.kinds[first];
      const uint32_t lower = swapped ? second : first;
      const uint32_t upper = swapped ? first : second;

      candidates.byKindPair[kindPairIndex(colliders.kinds[lower], colliders.kinds[upper])].push_back(CandidatePair{lower, upper});
    }

    bool fitsInGrid(double cell) {
      return cell >= -MaxCellCoordinate && cell <= MaxCellCoordinate;
    }

  }

  void UniformGrid::build(const ColliderSet& colliders, float cellSize) {
    cellSize_ = cellSize;

    collectEntries(colliders);
    sortIntoBuckets();
  }

  void UniformGrid::findCandidates(const ColliderSet& colliders, float cellSize, CandidateLists& candidates) {
    build(colliders, cellSize);

    candidates.clear();
    reportGridPairs(colliders, candidates);
    reportLargePairs(colliders, candidates);
  }

  void UniformGrid::collectEntries(const ColliderSet& colliders) {
    entries_.clear();
    largeColliders_.clear();
    isLarge_.assign(colliders.size(), 0);
    hasBinned_ = false;

    for (uint32_t collider = 0; collider < colliders.size(); ++collider) {
      const double cellMinX = std::floor(colliders.minX[collider] / cellSize_);
      const double cellMinY = std::floor(colliders.minY[collider] / cellSize_);
      const double cellMaxX = std::floor(colliders.maxX[collider] / cellSize_);
      const double cellMaxY = std::floor(colliders.maxY[collider] / cellSize_);

      // A comparison with NaN is false, so a bound that is not a number also lands in the large list instead of an int cast.
      const bool inRange = fitsInGrid(cellMinX) && fitsInGrid(cellMinY) && fitsInGrid(cellMaxX) && fitsInGrid(cellMaxY);

      if (!inRange || (cellMaxX - cellMinX + 1) * (cellMaxY - cellMinY + 1) > MaxCellsPerCollider) {
        largeColliders_.push_back(collider);
        isLarge_[collider] = 1;

        continue;
      }

      binBounds(colliders, collider);

      const int32_t lastCellX = cellOf(colliders.maxX[collider]);
      const int32_t lastCellY = cellOf(colliders.maxY[collider]);

      for (int32_t cellY = cellOf(colliders.minY[collider]); cellY <= lastCellY; ++cellY) {
        for (int32_t cellX = cellOf(colliders.minX[collider]); cellX <= lastCellX; ++cellX) {
          entries_.push_back(Entry{cellX, cellY, collider});
        }
      }
    }
  }

  void UniformGrid::binBounds(const ColliderSet& colliders, uint32_t collider) {
    binnedMinX_ = hasBinned_ ? std::min(binnedMinX_, colliders.minX[collider]) : colliders.minX[collider];
    binnedMinY_ = hasBinned_ ? std::min(binnedMinY_, colliders.minY[collider]) : colliders.minY[collider];
    binnedMaxX_ = hasBinned_ ? std::max(binnedMaxX_, colliders.maxX[collider]) : colliders.maxX[collider];
    binnedMaxY_ = hasBinned_ ? std::max(binnedMaxY_, colliders.maxY[collider]) : colliders.maxY[collider];
    hasBinned_ = true;
  }

  void UniformGrid::sortIntoBuckets() {
    const uint32_t bucketCount = std::max(MinBucketCount, std::bit_ceil(static_cast<uint32_t>(entries_.size()) * 2));
    const uint32_t bucketMask = bucketCount - 1;

    bucketMask_ = bucketMask;

    bucketStarts_.assign(bucketCount + 1, 0);

    for (const Entry& entry : entries_) {
      ++bucketStarts_[bucketOf(entry.cellX, entry.cellY, bucketMask) + 1];
    }

    for (uint32_t bucket = 0; bucket < bucketCount; ++bucket) {
      bucketStarts_[bucket + 1] += bucketStarts_[bucket];
    }

    bucketCursors_.assign(bucketStarts_.begin(), bucketStarts_.end() - 1);
    sortedEntries_.resize(entries_.size());

    for (const Entry& entry : entries_) {
      sortedEntries_[bucketCursors_[bucketOf(entry.cellX, entry.cellY, bucketMask)]++] = entry;
    }
  }

  // The report cell of a pair is the cell of the minimum corner of the AABBs' intersection: both colliders cover it, and no
  // other cell does, so each touching pair is reported once without remembering which pairs were seen.
  void UniformGrid::reportGridPairs(const ColliderSet& colliders, CandidateLists& candidates) const {
    for (uint32_t bucket = 0; bucket + 1 < bucketStarts_.size(); ++bucket) {
      for (uint32_t first = bucketStarts_[bucket]; first < bucketStarts_[bucket + 1]; ++first) {
        const Entry& entry = sortedEntries_[first];

        for (uint32_t second = first + 1; second < bucketStarts_[bucket + 1]; ++second) {
          const Entry& other = sortedEntries_[second];

          if (other.cellX != entry.cellX || other.cellY != entry.cellY) {
            continue;
          }

          if (!aabbsTouch(colliders, entry.collider, other.collider) || !masksAccept(colliders, entry.collider, other.collider)) {
            continue;
          }

          const float cornerX = std::max(colliders.minX[entry.collider], colliders.minX[other.collider]);
          const float cornerY = std::max(colliders.minY[entry.collider], colliders.minY[other.collider]);

          if (cellOf(cornerX) == entry.cellX && cellOf(cornerY) == entry.cellY) {
            report(colliders, entry.collider, other.collider, candidates);
          }
        }
      }
    }
  }

  void UniformGrid::reportLargePairs(const ColliderSet& colliders, CandidateLists& candidates) const {
    for (const uint32_t large : largeColliders_) {
      for (uint32_t other = 0; other < colliders.size(); ++other) {
        if (other == large || (isLarge_[other] != 0 && other < large)) {
          continue;
        }

        if (aabbsTouch(colliders, large, other) && masksAccept(colliders, large, other)) {
          report(colliders, large, other, candidates);
        }
      }
    }
  }

}
