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

namespace oly::ecs {
  class World;

  // Filters: tags (or components) the archetype must / must not have, without handing them to the system.
  template <class... Us>
  struct With {};
  template <class... Us>
  struct Without {};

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
    std::vector<detail::MatchedTable<Ts...>> matched_;

   public:
    // Unused in v1: reserved for the scheduler (R-QY-1).
    static constexpr std::array<bool, sizeof...(Ts)> writes{!std::is_const_v<Ts>...};

    // `with` = ids of Ts ∪ With<...>, sorted and without repetition; `without` likewise.
    Query(std::atomic<uint32_t>* iterating, std::vector<ComponentId> with, std::vector<ComponentId> without)
      : QueryCacheBase(iterating),
        with_(std::move(with)),
        without_(std::move(without)),
        componentIds_{componentId<std::remove_const_t<Ts>>()...} {}

    size_t matchedCount() const noexcept {
      return matched_.size();
    }

    // callback(std::span<Ts>...) once per non-empty table. Ts const → std::span<const T>.
    template <class F>
    void eachBlock(F&& callback) {
      detail::IterationGuard guard(iterating_);

      for (const detail::MatchedTable<Ts...>& matched : matched_) {
        detail::Table& table = matched.archetype->table;

        if (table.count() == 0) {
          continue;
        }

        callBlock(callback, table, matched, 0, table.count(), std::index_sequence_for<Ts...>{});
      }
    }

    // callback(Ts&...) or callback(Entity, Ts&...).
    template <class F>
    void each(F&& callback) {
      detail::IterationGuard guard(iterating_);

      for (const detail::MatchedTable<Ts...>& matched : matched_) {
        detail::Table& table = matched.archetype->table;
        const uint32_t rowCount = table.count();

        if (rowCount == 0) {
          continue;
        }

        callRows(callback, table, matched, 0, rowCount, std::index_sequence_for<Ts...>{});
      }
    }

    // Empties `blocks`, then appends blocks of at most `blockRows` rows: tables in matched order, rows in order.
    void collectBlocks(uint32_t blockRows, std::vector<RowBlock>& blocks) const {
      OLY_ASSERT(blockRows > 0, "collectBlocks: blockRows=0");
      blocks.clear();

      for (uint32_t index = 0; index < matched_.size(); ++index) {
        const uint32_t rowCount = matched_[index].archetype->table.count();

        for (uint32_t firstRow = 0; firstRow < rowCount; firstRow += blockRows) {
          blocks.push_back(RowBlock{index, firstRow, std::min(blockRows, rowCount - firstRow)});
        }
      }
    }

    // The caller holds iterationGuard(). callback(Ts&...) or callback(Entity, Ts&...).
    template <class F>
    void eachIn(const RowBlock& block, F&& callback) {
      const detail::MatchedTable<Ts...>& matched = checkedBlock("eachIn", block);

      callRows(callback, matched.archetype->table, matched, block.firstRow, block.rowCount, std::index_sequence_for<Ts...>{});
    }

    // The caller holds iterationGuard(). callback(std::span<Ts>...).
    template <class F>
    void eachBlockIn(const RowBlock& block, F&& callback) {
      const detail::MatchedTable<Ts...>& matched = checkedBlock("eachBlockIn", block);

      callBlock(callback, matched.archetype->table, matched, block.firstRow, block.rowCount, std::index_sequence_for<Ts...>{});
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
      const RowSummary summary = summarizeRows();
      OLY_ASSERT(summary.rowCount == 1, "single: %.*s with %u rows; expected 1", static_cast<int>(core::typeName<Query<Ts...>>().size()), core::typeName<Query<Ts...>>().data(), summary.rowCount);

      return firstRow(*summary.firstTable, std::index_sequence_for<Ts...>{});
    }

    std::optional<std::tuple<Entity, Ts&...>> trySingle() {
      const RowSummary summary = summarizeRows();
      OLY_ASSERT(summary.rowCount <= 1, "trySingle: %.*s with %u rows; expected 0 or 1", static_cast<int>(core::typeName<Query<Ts...>>().size()), core::typeName<Query<Ts...>>().data(), summary.rowCount);

      if (summary.rowCount == 0) {
        return std::nullopt;
      }

      return firstRow(*summary.firstTable, std::index_sequence_for<Ts...>{});
    }

   private:
    struct RowSummary {
      const detail::MatchedTable<Ts...>* firstTable = nullptr;
      uint32_t rowCount = 0;
    };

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
          onArchetypeCreated(*archetype);
        }
      }
    }

    bool matches(const detail::Archetype& archetype) const override {
      return detail::signatureMatches(archetype.signature, with_, without_);
    }

    bool isMatched(const detail::Archetype* archetype) const override {
      return std::any_of(matched_.begin(), matched_.end(), [archetype](const detail::MatchedTable<Ts...>& matched) { return matched.archetype == archetype; });
    }

    void onArchetypeCreated(detail::Archetype& archetype) override {
      if (!matches(archetype)) {
        return;
      }

      detail::MatchedTable<Ts...> matched{&archetype, {}};

      for (size_t i = 0; i < componentIds_.size(); ++i) {
        matched.columns[i] = detail::columnOf(archetype, componentIds_[i]);
      }

      matched_.push_back(matched);
    }

    template <class F, size_t... Is>
    static void callBlock(F& callback, detail::Table& table, const detail::MatchedTable<Ts...>& matched, uint32_t firstRow, uint32_t rowCount, std::index_sequence<Is...>) {
      callback(std::span<Ts>(reinterpret_cast<Ts*>(table.column(matched.columns[Is]).data) + firstRow, rowCount)...);
    }

    template <class F, size_t... Is>
    static void callRows(F& callback, detail::Table& table, const detail::MatchedTable<Ts...>& matched, uint32_t firstRow, uint32_t rowCount, std::index_sequence<Is...>) {
      std::tuple<Ts*...> columns{(reinterpret_cast<Ts*>(table.column(matched.columns[Is]).data) + firstRow)...};
      const Entity* entities = table.entities().data() + firstRow;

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
