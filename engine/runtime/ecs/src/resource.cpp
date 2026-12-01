#include "oly/ecs/resource.hpp"

#include <deque>
#include <string>
#include <unordered_map>

#include "oly/core/assert.hpp"

namespace oly::ecs {
  namespace {
    // Function with a local static: avoids initialization order problems, as the component registry does.
    // std::deque keeps stable references to each ResourceInfo.
    std::deque<ResourceInfo>& registry() {
      static std::deque<ResourceInfo> entries;
      return entries;
    }

    struct StableIdEntry {
      ResourceId id;
      std::string cppName;
    };

    std::unordered_map<core::StableId, StableIdEntry>& stableIds() {
      static std::unordered_map<core::StableId, StableIdEntry> entries;
      return entries;
    }
  }

  const ResourceInfo& resourceInfo(ResourceId id) {
    return registry()[id];
  }

  std::string_view resourceName(ResourceId id) {
    return resourceInfo(id).name;
  }

  uint32_t registeredResourceCount() noexcept {
    return static_cast<uint32_t>(registry().size());
  }

  std::optional<ResourceId> findResourceId(core::StableId stableId) noexcept {
    auto found = stableIds().find(stableId);

    if (found == stableIds().end()) {
      return std::nullopt;
    }

    return found->second.id;
  }

  ResourceId detail::registerResource(const ResourceInfo& info, std::string_view cppName) {
    if (info.stableId != core::NoStableId) {
      auto taken = stableIds().find(info.stableId);
      OLY_ASSERT(taken == stableIds().end(), "registerResource: stable id of \"%.*s\" is shared by %s and %.*s",
                 static_cast<int>(info.name.size()), info.name.data(),
                 taken == stableIds().end() ? "" : taken->second.cppName.c_str(), static_cast<int>(cppName.size()),
                 cppName.data());
    }

    registry().push_back(info);
    auto id = static_cast<ResourceId>(registry().size() - 1);

    if (info.stableId != core::NoStableId) {
      stableIds().emplace(info.stableId, StableIdEntry{id, std::string(cppName)});
    }

    return id;
  }

  bool detail::ResourceStore::adopt(ResourceId id, void* object, void (*destroy)(void* object) noexcept) {
    if (find(id) != nullptr) {
      return false;
    }

    if (id >= slots_.size()) {
      slots_.resize(size_t(id) + 1);
    }

    insertionOrder_.push_back(id);
    slots_[id] = ResourceSlot{object, destroy};
    return true;
  }

  detail::ResourceStore::~ResourceStore() {
    for (auto it = insertionOrder_.rbegin(); it != insertionOrder_.rend(); ++it) {
      const ResourceSlot& slot = slots_[*it];
      slot.destroy(slot.object);
    }
  }
}
