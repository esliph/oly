#pragma once

#include <algorithm>
#include <bit>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <type_traits>
#include <vector>

#include "oly/core/assert.hpp"
#include "oly/math/vector.hpp"

namespace oly::crowd2d {

  namespace detail {

    template <class T>
    concept GridPoint = std::is_trivially_copyable_v<T> && std::default_initializable<T> && requires(const T& value) { math::vectorOf(value); };

    inline constexpr double MaxCell = 0x1p30;

    struct CellRange {
      int32_t first;
      int32_t last;
    };

    inline uint32_t cellCount(const CellRange& range) {
      return static_cast<uint32_t>(range.last) - static_cast<uint32_t>(range.first) + 1;
    }

  }

  template <detail::GridPoint T>
  class PointGrid {
   private:
    double cellsPerUnit_;
    std::vector<T> added_;
    std::vector<T> points_;
    std::vector<uint32_t> places_;
    std::vector<uint32_t> starts_;
    uint32_t columnBits_ = 0;
    uint32_t columnMask_ = 0;
    uint32_t rowMask_ = 0;
    bool isBuilt_ = true;

   public:
    explicit PointGrid(float cellSize)
      : cellsPerUnit_(1.0 / cellSize) {
      OLY_ASSERT(std::isfinite(cellSize) && cellSize > 0.0f, "PointGrid: cellSize={:g} is not finite and above 0", static_cast<double>(cellSize));
    }

    void clear() {
      added_.clear();
      isBuilt_ = false;
    }

    // A build does not empty the grid: without a clear, the next one holds the earlier points too.
    void add(const T& point) {
      OLY_ASSERT(isInRange(point.x, point.y), "PointGrid::add: ({:g}, {:g}) is not finite or is more than 2^30 cells from the origin", static_cast<double>(point.x), static_cast<double>(point.y));

      added_.push_back(point);
      isBuilt_ = false;
    }

    void build() {
      const auto count = static_cast<uint32_t>(added_.size());
      const uint32_t placeCount = std::bit_ceil(std::max(count, 1u));
      const int placeBits = std::countr_zero(placeCount);

      columnBits_ = (placeBits + 1) / 2;
      columnMask_ = (1u << columnBits_) - 1;
      rowMask_ = (1u << (placeBits / 2)) - 1;

      places_.resize(count);
      points_.resize(count);

      // Each count goes two places ahead, so the scatter leaves every start in its final position.
      starts_.assign(placeCount + 2, 0);

      for (uint32_t index = 0; index < count; ++index) {
        places_[index] = placeOf(added_[index]);
        ++starts_[places_[index] + 2];
      }

      for (uint32_t place = 2; place < starts_.size(); ++place) {
        starts_[place] += starts_[place - 1];
      }

      for (uint32_t index = 0; index < count; ++index) {
        points_[starts_[places_[index] + 1]++] = added_[index];
      }

      isBuilt_ = true;
    }

    template <class F>
    void forEachWithin(const math::Vector2& center, float radius, F&& visit) const {
      OLY_ASSERT(isInRange(center.x, center.y), "PointGrid::forEachWithin: center ({:g}, {:g}) is not finite or is more than 2^30 cells from the origin", static_cast<double>(center.x),
                 static_cast<double>(center.y));
      OLY_ASSERT(std::isfinite(radius) && radius >= 0.0f, "PointGrid::forEachWithin: radius={:g} is not finite and at least 0", static_cast<double>(radius));
      OLY_ASSERT(isBuilt_, "PointGrid::forEachWithin: no build after the last add or clear");

      if (points_.empty()) {
        return;
      }

      const detail::CellRange columns = cellsWithin(center.x, radius);
      const detail::CellRange rows = cellsWithin(center.y, radius);
      const double radiusSquared = static_cast<double>(radius) * radius;

      const uint32_t firstColumn = static_cast<uint32_t>(columns.first) & columnMask_;
      const uint32_t columnCount = std::min(detail::cellCount(columns), columnMask_ + 1);
      const uint32_t beforeWrap = std::min(columnCount, columnMask_ + 1 - firstColumn);
      const uint32_t rowCount = std::min(detail::cellCount(rows), rowMask_ + 1);

      for (uint32_t offset = 0; offset < rowCount; ++offset) {
        const uint32_t rowStart = ((static_cast<uint32_t>(rows.first) + offset) & rowMask_) << columnBits_;

        visitRun(rowStart + firstColumn, rowStart + firstColumn + beforeWrap, center, radiusSquared, visit);
        visitRun(rowStart, rowStart + columnCount - beforeWrap, center, radiusSquared, visit);
      }
    }

    uint32_t size() const {
      return static_cast<uint32_t>(points_.size());
    }

   private:
    bool isInRange(float x, float y) const {
      return std::abs(x * cellsPerUnit_) <= detail::MaxCell && std::abs(y * cellsPerUnit_) <= detail::MaxCell;
    }

    int32_t cellOf(float coordinate) const {
      return static_cast<int32_t>(std::floor(coordinate * cellsPerUnit_));
    }

    uint32_t placeOf(const T& point) const {
      const auto column = static_cast<uint32_t>(cellOf(point.x));
      const auto row = static_cast<uint32_t>(cellOf(point.y));

      return ((row & rowMask_) << columnBits_) | (column & columnMask_);
    }

    detail::CellRange cellsWithin(float center, float radius) const {
      const double middle = center;
      // Rounding can accept a point just outside the radius; 2^-50 of the operands covers it.
      const double reach = radius + (std::abs(middle) + radius) * 0x1p-50;

      const double first = std::max((middle - reach) * cellsPerUnit_, -detail::MaxCell);
      const double last = std::min((middle + reach) * cellsPerUnit_, detail::MaxCell);

      return detail::CellRange{static_cast<int32_t>(std::floor(first)), static_cast<int32_t>(std::floor(last))};
    }

    template <class F>
    void visitRun(uint32_t firstPlace, uint32_t endPlace, const math::Vector2& center, double radiusSquared, F& visit) const {
      const uint32_t end = starts_[endPlace];

      for (uint32_t index = starts_[firstPlace]; index < end; ++index) {
        const T& point = points_[index];
        const double offsetX = static_cast<double>(point.x) - center.x;
        const double offsetY = static_cast<double>(point.y) - center.y;

        if (offsetX * offsetX + offsetY * offsetY <= radiusSquared) {
          visit(point);
        }
      }
    }
  };

}
