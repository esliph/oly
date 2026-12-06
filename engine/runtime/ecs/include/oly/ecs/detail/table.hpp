#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <vector>

#include "oly/ecs/component.hpp"
#include "oly/ecs/entity.hpp"
#include "oly/ecs/tick.hpp"

namespace oly::ecs::detail {
  // `destination` must not be constructed; `source` ends up destroyed.
  inline void relocateValue(const TypeInfo& info, void* destination, void* source) noexcept {
    if (info.trivial) {
      std::memcpy(destination, source, info.size);
    } else {
      info.moveConstruct(destination, source);
      info.destroy(source);
    }
  }

  inline void destroyValue(const TypeInfo& info, void* value) noexcept {
    if (!info.trivial) {
      info.destroy(value);
    }
  }

  // The compiler builtins, not std::atomic_ref: the Emscripten libc++ does not have it.
  static_assert(__atomic_always_lock_free(sizeof(Tick), nullptr));

  struct Column {
    const TypeInfo* info;
    std::byte* data = nullptr;
    Tick* ticks = nullptr;
    Tick largestTick = 0;

    void* at(uint32_t row) noexcept {
      return data + size_t(row) * info->size;
    }
    const void* at(uint32_t row) const noexcept {
      return data + size_t(row) * info->size;
    }

    void markRows(uint32_t firstRow, uint32_t rowCount, Tick tick) noexcept {
      std::fill_n(ticks + firstRow, rowCount, tick);
    }
    void raiseLargestTick(Tick tick) noexcept {
      largestTick = std::max(largestTick, tick);
    }
    // Relaxed atomics: a Lookup may mark the same row, or raise the largest tick, from several blocks of one parallel query.
    void markRow(uint32_t row, Tick tick) noexcept {
      __atomic_store_n(&ticks[row], tick, __ATOMIC_RELAXED);

      Tick seen = __atomic_load_n(&largestTick, __ATOMIC_RELAXED);
      while (seen < tick && !__atomic_compare_exchange_n(&largestTick, &seen, tick, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
      }
    }
  };

  class Table {
   private:
    std::vector<Column> columns_;
    std::vector<ComponentId> columnTypes_;
    std::vector<Entity> entities_;
    uint32_t count_ = 0, capacity_ = 0;

   public:
    explicit Table(std::span<const ComponentId> columnTypes);
    ~Table();
    Table(Table&&) noexcept;
    Table& operator=(Table&&) noexcept;
    Table(const Table&) = delete;
    Table& operator=(const Table&) = delete;

    uint32_t count() const noexcept {
      return count_;
    }
    uint32_t capacity() const noexcept {
      return capacity_;
    }

    // Returns the new row, DEAD (the caller constructs it); may reallocate the columns. Every column of the row is marked with `tick`.
    uint32_t pushUninitialized(Entity entity, Tick tick);
    // Appends the rows of a block, one copy per column: trivially copyable columns only (the caller checks). `columns` has one
    // pointer per column, null when `entities` is empty. Every column of the rows is marked with `tick`.
    void appendBlock(std::span<const Entity> entities, std::span<const std::byte* const> columns, Tick tick);
    void destroyRow(uint32_t row) noexcept; // live row → dead
    std::optional<Entity> fillHole(uint32_t row) noexcept; // fills the dead row with the last one; returns the displaced entity, if any

    std::span<const Entity> entities() const noexcept {
      return entities_;
    }
    Column& column(uint16_t index) noexcept {
      return columns_[index];
    }
    const Column& column(uint16_t index) const noexcept {
      return columns_[index];
    }
    uint16_t columnCount() const noexcept {
      return static_cast<uint16_t>(columns_.size());
    }
    std::span<const ComponentId> columnTypes() const noexcept {
      return columnTypes_;
    }

   private:
    void reserve(uint32_t newCapacity);
    void releaseAll() noexcept;
  };
}
