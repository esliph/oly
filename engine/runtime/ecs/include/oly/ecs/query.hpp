#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "oly/core/assert.hpp"
#include "oly/core/small_map.hpp"
#include "oly/core/type_name.hpp"
#include "oly/ecs/component.hpp"
#include "oly/ecs/detail/archetype.hpp"
#include "oly/ecs/detail/query_cache.hpp"
#include "oly/ecs/tick.hpp"

namespace oly::ecs {
  class World;

  // Filters: tags (or components) the archetype must / must not have, without handing them to the system.
  template <class... Us>
  struct With {};
  template <class... Us>
  struct Without {};
  // Matches like With<T> and keeps only the rows whose T changed since the `lastRun` of the ChangeTicks given to the
  // iteration. T is a data component and a query takes at most one. Only the row visits (each, eachIn) honor it.
  template <class T>
  struct Changed {};

  // `table` indexes the query's matched tables; `firstRow` and `rowCount` are rows of that table.
  struct RowBlock {
    uint32_t table;
    uint32_t firstRow;
    uint32_t rowCount;
  };

  // Owned by the World and valid while it exists. During each/eachBlock the World is marked
  // as iterating: a direct structural change is a contract error (OLY_ASSERT) and must go through a
  // CommandBuffer. Spans and references handed to the callback are only valid inside it.
  template <class... Ts>
  class Query : public detail::QueryCacheBase {
    static_assert((!std::is_empty_v<std::remove_const_t<Ts>> && ...),
                  "tag in Query<Ts...> is not allowed; use With<Tag>/Without<Tag> (R-QY-2)");
    static_assert(((!std::is_reference_v<Ts> && !std::is_volatile_v<Ts>) && ...),
                  "Query<Ts...> accepts only T or const T");

   private:
    friend class World;

    std::vector<ComponentId> with_, without_;
    std::array<ComponentId, sizeof...(Ts)> componentIds_;
    ComponentId changedId_;
    std::vector<detail::MatchedTable<Ts...>> matched_;

   public:
    static constexpr std::array<bool, sizeof...(Ts)> writes{!std::is_const_v<Ts>...};

    // `with` = ids of Ts ∪ With<...> ∪ Changed<...>, sorted and without repetition; `without` likewise. `changed` is
    // NoComponent without a Changed filter.
    Query(std::atomic<uint32_t>* iterating, const Tick* changeTick, std::vector<ComponentId> with, std::vector<ComponentId> without, ComponentId changed)
      : QueryCacheBase(iterating, changeTick),
        with_(std::move(with)),
        without_(std::move(without)),
        componentIds_{componentId<std::remove_const_t<Ts>>()...},
        changedId_(changed) {}

    size_t matchedCount() const noexcept {
      return matched_.size();
    }

    bool hasChangedFilter() const noexcept {
      return changedId_ != detail::NoComponent;
    }

    // Every iteration marks the mutable columns of the rows it visits with `ticks.current` (a mutable column is one whose
    // T is not const); without ticks, with the World's change tick and a `lastRun` of 0, so a Changed filter keeps every row.

    // callback(std::span<Ts>...) once per non-empty table. Ts const → std::span<const T>. A contract error on a Changed filter.
    template <class F>
    void eachBlock(F&& callback) {
      eachBlock(currentTicks(), std::forward<F>(callback));
    }

    template <class F>
    void eachBlock(const ChangeTicks& ticks, F&& callback) {
      assertNoChangedFilter("eachBlock");
      assertTicks("eachBlock", ticks);
      detail::IterationGuard guard(iterating_);

      for (const detail::MatchedTable<Ts...>& matched : matched_) {
        detail::Table& table = matched.archetype->table;

        if (table.count() == 0) {
          continue;
        }

        markWritten(table, matched, 0, table.count(), ticks.current, true, std::index_sequence_for<Ts...>{});
        callBlock(callback, table, matched, 0, table.count(), std::index_sequence_for<Ts...>{});
      }
    }

    // callback(Ts&...) or callback(Entity, Ts&...).
    template <class F>
    void each(F&& callback) {
      each(currentTicks(), std::forward<F>(callback));
    }

    template <class F>
    void each(const ChangeTicks& ticks, F&& callback) {
      assertTicks("each", ticks);
      detail::IterationGuard guard(iterating_);

      for (const detail::MatchedTable<Ts...>& matched : matched_) {
        detail::Table& table = matched.archetype->table;
        const uint32_t rowCount = table.count();

        if (rowCount == 0 || unchangedSince(table, matched, ticks.lastRun)) {
          continue;
        }

        callRows(callback, table, matched, 0, rowCount, ticks, true, std::index_sequence_for<Ts...>{});
      }
    }

    // Empties `blocks`, then appends blocks of at most `blockRows` rows: tables in matched order, rows in order. A table whose
    // Changed column has not changed since `ticks.lastRun` is left out. The mutable columns of every table it keeps get their
    // largest tick raised here, so the blocks that run in parallel write only their own row ticks.
    void collectBlocks(uint32_t blockRows, std::vector<RowBlock>& blocks) {
      collectBlocks(blockRows, currentTicks(), blocks);
    }

    void collectBlocks(uint32_t blockRows, const ChangeTicks& ticks, std::vector<RowBlock>& blocks) {
      OLY_ASSERT(blockRows > 0, "collectBlocks: blockRows=0");
      assertTicks("collectBlocks", ticks);
      blocks.clear();

      for (uint32_t index = 0; index < matched_.size(); ++index) {
        detail::Table& table = matched_[index].archetype->table;
        const uint32_t rowCount = table.count();

        if (rowCount == 0 || unchangedSince(table, matched_[index], ticks.lastRun)) {
          continue;
        }

        raiseWritten(table, matched_[index], ticks.current, std::index_sequence_for<Ts...>{});

        for (uint32_t firstRow = 0; firstRow < rowCount; firstRow += blockRows) {
          blocks.push_back(RowBlock{index, firstRow, std::min(blockRows, rowCount - firstRow)});
        }
      }
    }

    // The caller holds iterationGuard(). callback(Ts&...) or callback(Entity, Ts&...).
    template <class F>
    void eachIn(const RowBlock& block, F&& callback) {
      eachIn(currentTicks(), block, std::forward<F>(callback));
    }

    template <class F>
    void eachIn(const ChangeTicks& ticks, const RowBlock& block, F&& callback) {
      assertTicks("eachIn", ticks);
      const detail::MatchedTable<Ts...>& matched = checkedBlock("eachIn", block);
      assertRaised("eachIn", matched, ticks, std::index_sequence_for<Ts...>{});

      callRows(callback, matched.archetype->table, matched, block.firstRow, block.rowCount, ticks, false, std::index_sequence_for<Ts...>{});
    }

    // The caller holds iterationGuard(). callback(std::span<Ts>...). A contract error on a Changed filter.
    template <class F>
    void eachBlockIn(const RowBlock& block, F&& callback) {
      eachBlockIn(currentTicks(), block, std::forward<F>(callback));
    }

    template <class F>
    void eachBlockIn(const ChangeTicks& ticks, const RowBlock& block, F&& callback) {
      assertNoChangedFilter("eachBlockIn");
      assertTicks("eachBlockIn", ticks);
      const detail::MatchedTable<Ts...>& matched = checkedBlock("eachBlockIn", block);
      assertRaised("eachBlockIn", matched, ticks, std::index_sequence_for<Ts...>{});
      detail::Table& table = matched.archetype->table;

      markWritten(table, matched, block.firstRow, block.rowCount, ticks.current, false, std::index_sequence_for<Ts...>{});
      callBlock(callback, table, matched, block.firstRow, block.rowCount, std::index_sequence_for<Ts...>{});
    }

    std::span<const Entity> entitiesOf(const RowBlock& block) const {
      return matched_[block.table].archetype->table.entities().subspan(block.firstRow, block.rowCount);
    }

    [[nodiscard]] detail::IterationGuard iterationGuard() {
      return detail::IterationGuard(iterating_);
    }

    // The query's only row, as (Entity, Ts&...). No iteration: it calls no user code, so
    // the references stay valid until the next structural change. With 0 rows the behavior is undefined.
    std::tuple<Entity, Ts&...> single() {
      return single(currentTicks());
    }

    std::tuple<Entity, Ts&...> single(const ChangeTicks& ticks) {
      assertNoChangedFilter("single");
      assertTicks("single", ticks);
      const RowSummary summary = summarizeRows();
      OLY_ASSERT(summary.rowCount == 1, "single: %.*s with %u rows; expected 1", static_cast<int>(core::typeName<Query<Ts...>>().size()), core::typeName<Query<Ts...>>().data(), summary.rowCount);

      markWritten(summary.firstTable->archetype->table, *summary.firstTable, 0, 1, ticks.current, true, std::index_sequence_for<Ts...>{});
      return firstRow(*summary.firstTable, std::index_sequence_for<Ts...>{});
    }

    std::optional<std::tuple<Entity, Ts&...>> trySingle() {
      return trySingle(currentTicks());
    }

    std::optional<std::tuple<Entity, Ts&...>> trySingle(const ChangeTicks& ticks) {
      assertNoChangedFilter("trySingle");
      assertTicks("trySingle", ticks);
      const RowSummary summary = summarizeRows();
      OLY_ASSERT(summary.rowCount <= 1, "trySingle: %.*s with %u rows; expected 0 or 1", static_cast<int>(core::typeName<Query<Ts...>>().size()), core::typeName<Query<Ts...>>().data(), summary.rowCount);

      if (summary.rowCount == 0) {
        return std::nullopt;
      }

      markWritten(summary.firstTable->archetype->table, *summary.firstTable, 0, 1, ticks.current, true, std::index_sequence_for<Ts...>{});
      return firstRow(*summary.firstTable, std::index_sequence_for<Ts...>{});
    }

   private:
    struct RowSummary {
      const detail::MatchedTable<Ts...>* firstTable = nullptr;
      uint32_t rowCount = 0;
    };

    ChangeTicks currentTicks() const noexcept {
      return ChangeTicks{*changeTick_, 0};
    }

    void assertTicks([[maybe_unused]] const char* operation, [[maybe_unused]] const ChangeTicks& ticks) const {
      OLY_ASSERT(ticks.current <= *changeTick_, "%s: %.*s ticks.current=%llu above the change tick=%llu", operation, static_cast<int>(core::typeName<Query<Ts...>>().size()),
                 core::typeName<Query<Ts...>>().data(), static_cast<unsigned long long>(ticks.current), static_cast<unsigned long long>(*changeTick_));
    }

    // I-15: collectBlocks raised the largest tick to the ticks of the blocks; other ticks here would write row ticks above it.
    template <size_t... Is>
    void assertRaised([[maybe_unused]] const char* operation, [[maybe_unused]] const detail::MatchedTable<Ts...>& matched, [[maybe_unused]] const ChangeTicks& ticks, std::index_sequence<Is...>) const {
      (
        [&] {
          if constexpr (writes[Is]) {
            [[maybe_unused]] const Tick largest = matched.archetype->table.column(matched.columns[Is]).largestTick;
            OLY_ASSERT(ticks.current <= largest, "%s: %.*s ticks.current=%llu above the largest tick=%llu of a mutable column; use the ticks given to collectBlocks", operation, static_cast<int>(core::typeName<Query<Ts...>>().size()),
                       core::typeName<Query<Ts...>>().data(), static_cast<unsigned long long>(ticks.current), static_cast<unsigned long long>(largest));
          }
        }(),
        ...);
    }

    void assertNoChangedFilter([[maybe_unused]] const char* operation) const {
      OLY_ASSERT(!hasChangedFilter(), "%s: %.*s has a Changed filter, which only each and eachIn honor", operation, static_cast<int>(core::typeName<Query<Ts...>>().size()),
                 core::typeName<Query<Ts...>>().data());
    }

    bool unchangedSince(const detail::Table& table, const detail::MatchedTable<Ts...>& matched, Tick lastRun) const noexcept {
      return matched.changedColumn != detail::NoColumn && table.column(matched.changedColumn).largestTick <= lastRun;
    }

    // Row ticks of the mutable columns; the largest tick too when `raise`.
    template <size_t... Is>
    static void markWritten([[maybe_unused]] detail::Table& table, [[maybe_unused]] const detail::MatchedTable<Ts...>& matched, [[maybe_unused]] uint32_t firstRow, [[maybe_unused]] uint32_t rowCount, [[maybe_unused]] Tick tick, [[maybe_unused]] bool raise, std::index_sequence<Is...>) {
      (
        [&] {
          if constexpr (writes[Is]) {
            detail::Column& column = table.column(matched.columns[Is]);
            column.markRows(firstRow, rowCount, tick);

            if (raise) {
              column.raiseLargestTick(tick);
            }
          }
        }(),
        ...);
    }

    template <size_t... Is>
    static void raiseWritten([[maybe_unused]] detail::Table& table, [[maybe_unused]] const detail::MatchedTable<Ts...>& matched, [[maybe_unused]] Tick tick, std::index_sequence<Is...>) {
      (
        [&] {
          if constexpr (writes[Is]) {
            table.column(matched.columns[Is]).raiseLargestTick(tick);
          }
        }(),
        ...);
    }

    RowSummary summarizeRows() const {
      RowSummary summary;

      for (const detail::MatchedTable<Ts...>& matched : matched_) {
        const uint32_t tableRows = matched.archetype->table.count();

        if (tableRows != 0 && summary.firstTable == nullptr) {
          summary.firstTable = &matched;
        }

        summary.rowCount += tableRows;
      }

      return summary;
    }

    // Once per block, outside the row loop.
    const detail::MatchedTable<Ts...>& checkedBlock([[maybe_unused]] const char* operation, [[maybe_unused]] const RowBlock& block) const {
      OLY_ASSERT(iterating_->load(std::memory_order_relaxed) > 0, "%s: %.*s without an iterationGuard()", operation, static_cast<int>(core::typeName<Query<Ts...>>().size()), core::typeName<Query<Ts...>>().data());
      OLY_ASSERT(block.table < matched_.size() && block.firstRow + block.rowCount <= matched_[block.table].archetype->table.count(),
                 "%s: %.*s block table=%u rows=%u+%u is stale or out of range", operation, static_cast<int>(core::typeName<Query<Ts...>>().size()), core::typeName<Query<Ts...>>().data(), block.table, block.firstRow, block.rowCount);

      return matched_[block.table];
    }

    template <size_t... Is>
    static std::tuple<Entity, Ts&...> firstRow(const detail::MatchedTable<Ts...>& matched, std::index_sequence<Is...>) {
      detail::Table& table = matched.archetype->table;
      return std::tuple<Entity, Ts&...>(table.entities()[0], reinterpret_cast<Ts*>(table.column(matched.columns[Is]).data)[0]...);
    }

    // With `smallest`, walks only the archetypes of the smallest componentIndex (R-QY-3).
    void initialize(const std::vector<std::unique_ptr<detail::Archetype>>& all, const core::SmallMap<detail::ArchetypeId, uint16_t>* smallest) {
      if (smallest) {
        for (const auto& [archetypeId, column] : *smallest) {
          onArchetypeCreated(*all[archetypeId]);
        }
      } else {
        for (const auto& archetype : all) {
          if (archetype) {
            onArchetypeCreated(*archetype);
          }
        }
      }
    }

    bool matches(const detail::Archetype& archetype) const override {
      return detail::signatureMatches(archetype.signature, with_, without_);
    }

    bool isMatched(const detail::Archetype* archetype) const override {
      return std::any_of(matched_.begin(), matched_.end(), [archetype](const detail::MatchedTable<Ts...>& matched) { return matched.archetype == archetype; });
    }

    std::vector<const detail::Archetype*> matchedArchetypes() const override {
      std::vector<const detail::Archetype*> archetypes;
      archetypes.reserve(matched_.size());

      for (const detail::MatchedTable<Ts...>& matched : matched_) {
        archetypes.push_back(matched.archetype);
      }

      return archetypes;
    }

    void onArchetypeRemoved(const detail::Archetype& archetype) override {
      std::erase_if(matched_, [&archetype](const detail::MatchedTable<Ts...>& matched) { return matched.archetype == &archetype; });
    }

    void onArchetypeCreated(detail::Archetype& archetype) override {
      if (!matches(archetype)) {
        return;
      }

      detail::MatchedTable<Ts...> matched{&archetype, {}};

      for (size_t i = 0; i < componentIds_.size(); ++i) {
        matched.columns[i] = detail::columnOf(archetype, componentIds_[i]);
      }

      if (hasChangedFilter()) {
        matched.changedColumn = detail::columnOf(archetype, changedId_);
      }

      if (matched_.empty() || matched_.back().archetype->id < archetype.id) {
        matched_.push_back(matched);
        return;
      }

      const auto position = std::lower_bound(matched_.begin(), matched_.end(), archetype.id, [](const detail::MatchedTable<Ts...>& entry, detail::ArchetypeId id) { return entry.archetype->id < id; });
      matched_.insert(position, matched);
    }

    template <class F, size_t... Is>
    static void callBlock(F& callback, detail::Table& table, const detail::MatchedTable<Ts...>& matched, uint32_t firstRow, uint32_t rowCount, std::index_sequence<Is...>) {
      callback(std::span<Ts>(reinterpret_cast<Ts*>(table.column(matched.columns[Is]).data) + firstRow, rowCount)...);
    }

    template <class F, size_t... Is>
    static void callRows(F& callback, detail::Table& table, const detail::MatchedTable<Ts...>& matched, uint32_t firstRow, uint32_t rowCount, const ChangeTicks& ticks, bool raise, std::index_sequence<Is...> sequence) {
      std::tuple<Ts*...> columns{(reinterpret_cast<Ts*>(table.column(matched.columns[Is]).data) + firstRow)...};
      const Entity* entities = table.entities().data() + firstRow;

      if (matched.changedColumn != detail::NoColumn) {
        const Tick* changedTicks = table.column(matched.changedColumn).ticks + firstRow;
        bool visited = false;

        for (uint32_t row = 0; row < rowCount; ++row) {
          if (changedTicks[row] > ticks.lastRun) {
            markWritten(table, matched, firstRow + row, 1, ticks.current, false, sequence);
            visited = true;

            if constexpr (std::is_invocable_v<F&, Entity, Ts&...>) {
              callback(entities[row], std::get<Is>(columns)[row]...);
            } else {
              callback(std::get<Is>(columns)[row]...);
            }
          }
        }

        if (visited && raise) {
          raiseWritten(table, matched, ticks.current, sequence);
        }

        return;
      }

      markWritten(table, matched, firstRow, rowCount, ticks.current, raise, sequence);

      if constexpr (std::is_invocable_v<F&, Entity, Ts&...>) {
        for (uint32_t row = 0; row < rowCount; ++row) {
          callback(entities[row], std::get<Is>(columns)[row]...);
        }
      } else {
        for (uint32_t row = 0; row < rowCount; ++row) {
          callback(std::get<Is>(columns)[row]...);
        }
      }
    }
  };
}
