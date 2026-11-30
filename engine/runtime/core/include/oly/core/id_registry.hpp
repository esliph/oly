#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "oly/core/stable_id.hpp"

namespace oly::core {
  inline constexpr uint32_t UnresolvedId = 0;

  // Maps a stable id to a dense id, assigned from 1 in resolution order. Not for persisting.
  class IdRegistry {
   private:
    std::vector<std::pair<StableId, std::string>> entries_;
    std::unordered_map<StableId, uint32_t> idByStableId_;

   public:
    // The id of `stableId`, assigning the next one on the first call. The same stable id with another name is a
    // collision (OLY_ASSERT naming both names and the id).
    uint32_t resolve(StableId stableId, std::string_view qualifiedName);
    uint32_t find(StableId stableId) const noexcept; // UnresolvedId when absent
    std::string_view name(uint32_t id) const; // id in [1, count()]
    StableId stableId(uint32_t id) const;
    uint32_t count() const noexcept;
  };
}
