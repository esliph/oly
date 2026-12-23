#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <span>
#include <vector>

#include "oly/ecs/component.hpp"
#include "oly/ecs/detail/archetype.hpp"
#include "oly/ecs/tick.hpp"

namespace oly::ecs::detail {

  class QueryCacheBase {
   protected:
    std::atomic<uint32_t>* iterating_;
    const Tick* changeTick_; // the World's: what a mutable iteration marks with when the caller gives no ticks

   public:
    QueryCacheBase(std::atomic<uint32_t>* iterating, const Tick* changeTick)
      : iterating_(iterating),
        changeTick_(changeTick) {}
    virtual ~QueryCacheBase() = default;

    virtual void onArchetypeCreated(Archetype& archetype) = 0;
    virtual void onArchetypeRemoved(const Archetype& archetype) = 0;
    virtual bool matches(const Archetype& archetype) const = 0;
    virtual bool isMatched(const Archetype* archetype) const = 0;
    // The matched tables, in matched order. For checkInvariants: the pointers are only compared, never dereferenced, because an
    // entry that survived a removal dangles.
    virtual std::vector<const Archetype*> matchedArchetypes() const = 0;
  };

  // `signature`, `with` and `without` must be sorted.
  inline bool signatureMatches(const Signature& signature, std::span<const ComponentId> with, std::span<const ComponentId> without) {
    if (!std::includes(signature.begin(), signature.end(), with.begin(), with.end())) {
      return false;
    }

    for (const ComponentId componentId : without) {
      if (std::binary_search(signature.begin(), signature.end(), componentId)) {
        return false;
      }
    }

    return true;
  }

  struct IterationGuard {
    std::atomic<uint32_t>* counter_;

    explicit IterationGuard(std::atomic<uint32_t>* counter) noexcept
      : counter_(counter) {
      counter_->fetch_add(1, std::memory_order_relaxed);
    }
    ~IterationGuard() {
      counter_->fetch_sub(1, std::memory_order_relaxed);
    }
    IterationGuard(const IterationGuard&) = delete;
    IterationGuard& operator=(const IterationGuard&) = delete;
  };

  template <class... Ts>
  struct MatchedTable {
    Archetype* archetype;
    std::array<uint16_t, sizeof...(Ts)> columns;
    uint16_t changedColumn = NoColumn; // the column of the Changed<T> filter, NoColumn without one
  };

  struct MatchedTableById {
    Archetype* archetype;
    std::vector<uint16_t> columns; // columns[i] is the column of components()[i]
  };

}
