#include "oly/core/id_registry.hpp"

#include "oly/core/assert.hpp"

namespace oly::core {
  uint32_t IdRegistry::resolve(StableId stableId, std::string_view qualifiedName) {
    auto found = idByStableId_.find(stableId);

    if (found != idByStableId_.end()) {
      const std::string& existingName = entries_[found->second - 1].second;
      OLY_ASSERT(existingName == qualifiedName, "resolve: stable id 0x%llx is shared by \"%s\" and \"%.*s\"",
                 static_cast<unsigned long long>(stableId), existingName.c_str(), static_cast<int>(qualifiedName.size()),
                 qualifiedName.data());
      return found->second;
    }

    entries_.emplace_back(stableId, std::string(qualifiedName));
    auto id = static_cast<uint32_t>(entries_.size());
    idByStableId_.emplace(stableId, id);
    return id;
  }

  uint32_t IdRegistry::find(StableId stableId) const noexcept {
    auto found = idByStableId_.find(stableId);
    return found == idByStableId_.end() ? UnresolvedId : found->second;
  }

  std::string_view IdRegistry::name(uint32_t id) const {
    OLY_ASSERT(id >= 1 && id <= entries_.size(), "name: id %u is outside [1, %zu]", id, entries_.size());
    return entries_[id - 1].second;
  }

  StableId IdRegistry::stableId(uint32_t id) const {
    OLY_ASSERT(id >= 1 && id <= entries_.size(), "stableId: id %u is outside [1, %zu]", id, entries_.size());
    return entries_[id - 1].first;
  }

  uint32_t IdRegistry::count() const noexcept {
    return static_cast<uint32_t>(entries_.size());
  }
}
