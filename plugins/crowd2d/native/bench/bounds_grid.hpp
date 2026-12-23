#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "oly/math/vector.hpp"

namespace oly::crowd2d::bench {

  // The grid that PointGrid is measured against: its cells cover the bounds of the points.
  template <class T>
  class BoundsGrid {
   private:
    struct CellRange {
      int64_t first;
      int64_t last;
    };

    double baseCellsPerUnit_;
    double cellsPerUnit_;
    std::vector<T> added_;
    std::vector<T> points_;
    std::vector<uint32_t> places_;
    std::vector<uint32_t> starts_;
    CellRange columns_{0, -1};
    CellRange rows_{0, -1};

   public:
    explicit BoundsGrid(float cellSize)
      : baseCellsPerUnit_(1.0 / cellSize),
        cellsPerUnit_(baseCellsPerUnit_) {
    }

    void clear() {
      added_.clear();
    }

    void add(const T& point) {
      added_.push_back(point);
    }

    void build() {
      const auto count = static_cast<uint32_t>(added_.size());

      places_.resize(count);
      points_.resize(count);

      if (count == 0) {
        return;
      }

      const uint64_t cellCount = fitCells(count);

      starts_.assign(cellCount + 2, 0);

      for (uint32_t index = 0; index < count; ++index) {
        places_[index] = placeOf(added_[index]);
        ++starts_[places_[index] + 2];
      }

      for (uint64_t place = 2; place < starts_.size(); ++place) {
        starts_[place] += starts_[place - 1];
      }

      for (uint32_t index = 0; index < count; ++index) {
        points_[starts_[places_[index] + 1]++] = added_[index];
      }
    }

    template <class F>
    void forEachWithin(const math::Vector2& center, float radius, F&& visit) const {
      if (points_.empty()) {
        return;
      }

      const CellRange columns = cellsWithin(center.x, radius, columns_);
      const CellRange rows = cellsWithin(center.y, radius, rows_);

      if (columns.first > columns.last) {
        return;
      }

      const double radiusSquared = static_cast<double>(radius) * radius;
      const int64_t width = columns_.last - columns_.first + 1;

      for (int64_t row = rows.first; row <= rows.last; ++row) {
        const int64_t rowStart = (row - rows_.first) * width - columns_.first;
        const uint32_t end = starts_[rowStart + columns.last + 1];

        for (uint32_t index = starts_[rowStart + columns.first]; index < end; ++index) {
          const T& point = points_[index];
          const double offsetX = static_cast<double>(point.x) - center.x;
          const double offsetY = static_cast<double>(point.y) - center.y;

          if (offsetX * offsetX + offsetY * offsetY <= radiusSquared) {
            visit(point);
          }
        }
      }
    }

    uint32_t size() const {
      return static_cast<uint32_t>(points_.size());
    }

   private:
    int64_t cellOf(double coordinate) const {
      return static_cast<int64_t>(std::floor(coordinate * cellsPerUnit_));
    }

    uint64_t fitCells(uint32_t count) {
      float minimumX = added_.front().x;
      float maximumX = minimumX;
      float minimumY = added_.front().y;
      float maximumY = minimumY;

      for (const T& point : added_) {
        minimumX = std::min(minimumX, point.x);
        maximumX = std::max(maximumX, point.x);
        minimumY = std::min(minimumY, point.y);
        maximumY = std::max(maximumY, point.y);
      }

      const uint64_t cellLimit = std::max<uint64_t>(64, uint64_t{4} * count);

      cellsPerUnit_ = baseCellsPerUnit_;

      while (true) {
        columns_ = CellRange{cellOf(minimumX), cellOf(maximumX)};
        rows_ = CellRange{cellOf(minimumY), cellOf(maximumY)};

        const auto width = static_cast<uint64_t>(columns_.last - columns_.first + 1);
        const auto height = static_cast<uint64_t>(rows_.last - rows_.first + 1);

        if (width * height <= cellLimit) {
          return width * height;
        }

        cellsPerUnit_ *= 0.5;
      }
    }

    uint32_t placeOf(const T& point) const {
      const int64_t width = columns_.last - columns_.first + 1;

      return static_cast<uint32_t>((cellOf(point.y) - rows_.first) * width + cellOf(point.x) - columns_.first);
    }

    CellRange cellsWithin(float center, float radius, const CellRange& bounds) const {
      const double middle = center;
      const double reach = radius + (std::abs(middle) + radius) * 0x1p-50;

      return CellRange{std::max(cellOf(middle - reach), bounds.first), std::min(cellOf(middle + reach), bounds.last)};
    }
  };

}
