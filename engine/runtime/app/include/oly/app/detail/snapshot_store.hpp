#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "oly/ecs/resource.hpp"

namespace oly::app::detail {

  // The two instances of one snapshot type. Which one is the front is the Engine's single index, so the entry holds none.
  struct SnapshotEntry {
    std::array<void*, 2> instances{};
    void (*destroy)(void* instance) noexcept = nullptr;
  };

  // Owns the entries by ResourceId of the snapshot type. An entry never moves, so a resolved system keeps its address.
  class SnapshotStore {
   private:
    std::vector<std::unique_ptr<SnapshotEntry>> entries_;
    std::vector<SnapshotEntry*> byId_;

   public:
    SnapshotStore() = default;
    SnapshotStore(const SnapshotStore&) = delete;
    SnapshotStore& operator=(const SnapshotStore&) = delete;

    ~SnapshotStore() {
      for (const std::unique_ptr<SnapshotEntry>& entry : entries_) {
        entry->destroy(entry->instances[0]);
        entry->destroy(entry->instances[1]);
      }
    }

    SnapshotEntry* find(ecs::ResourceId id) const noexcept {
      return id < byId_.size() ? byId_[id] : nullptr;
    }

    // Two default-constructed instances; false, and no change, when the type already has an entry.
    template <class T>
    bool add(ecs::ResourceId id) {
      if (find(id) != nullptr) {
        return false;
      }

      std::unique_ptr<T> first = std::make_unique<T>();
      std::unique_ptr<T> second = std::make_unique<T>();

      auto entry = std::make_unique<SnapshotEntry>();
      entry->instances = {first.get(), second.get()};
      entry->destroy = [](void* instance) noexcept { delete static_cast<T*>(instance); };

      entries_.push_back(std::move(entry));

      if (byId_.size() <= id) {
        byId_.resize(id + 1, nullptr);
      }

      byId_[id] = entries_.back().get();

      first.release();
      second.release();

      return true;
    }
  };

}
