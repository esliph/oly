#include "oly/ecs/component.hpp"

#include <deque>
#include <string>
#include <unordered_map>

#include "oly/core/assert.hpp"

namespace oly::ecs {
  namespace {
    // Function with a local static: avoids initialization order problems (R-TI-4).
    // std::deque keeps stable references to each TypeInfo.
    std::deque<TypeInfo>& registry() {
      static std::deque<TypeInfo> entries;
      return entries;
    }

    struct StableIdEntry {
      ComponentId id;
      std::string cppName;
    };

    std::unordered_map<core::StableId, StableIdEntry>& stableIds() {
      static std::unordered_map<core::StableId, StableIdEntry> entries;
      return entries;
    }
  }

  const TypeInfo& typeInfo(ComponentId id) {
    return registry()[id];
  }

  uint32_t registeredTypeCount() noexcept {
    return static_cast<uint32_t>(registry().size());
  }

  std::optional<ComponentId> findComponentId(core::StableId stableId) noexcept {
    auto found = stableIds().find(stableId);

    if (found == stableIds().end()) {
      return std::nullopt;
    }

    return found->second.id;
  }

  ComponentId detail::registerType(const TypeInfo& info, std::string_view cppName) {
    if (info.stableId != core::NoStableId) {
      auto taken = stableIds().find(info.stableId);
      OLY_ASSERT(taken == stableIds().end(), "registerType: stable id of \"%.*s\" is shared by %s and %.*s",
                 static_cast<int>(info.name.size()), info.name.data(),
                 taken == stableIds().end() ? "" : taken->second.cppName.c_str(), static_cast<int>(cppName.size()),
                 cppName.data());
    }

    registry().push_back(info);
    auto id = static_cast<ComponentId>(registry().size() - 1);

    if (info.stableId != core::NoStableId) {
      stableIds().emplace(info.stableId, StableIdEntry{id, std::string(cppName)});
    }

    return id;
  }
}
