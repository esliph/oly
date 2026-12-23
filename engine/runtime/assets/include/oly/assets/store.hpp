#pragma once

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "oly/assets/handle.hpp"

namespace oly::assets {

  class AssetServer;

  // The loaded assets of one type, a World resource indexed by slot. Outside systems only the apply point writes it.
  template <class T>
  class Assets {
   private:
    struct Entry {
      std::unique_ptr<T> value;
      uint32_t generation = 0;
    };

    std::vector<Entry> entries_;

   public:
    // nullptr unless the asset is Loaded and the handle's generation is the slot's.
    const T* get(Handle<T> handle) const noexcept {
      return find(handle.untyped);
    }

    T* get(Handle<T> handle) noexcept {
      return find(handle.untyped);
    }

   private:
    friend class AssetServer;

    T* find(UntypedHandle handle) const noexcept {
      if (handle.slot >= entries_.size()) {
        return nullptr;
      }

      const Entry& entry = entries_[handle.slot];

      return entry.generation == handle.generation ? entry.value.get() : nullptr;
    }

    void place(UntypedHandle handle, std::unique_ptr<T> value) {
      if (handle.slot >= entries_.size()) {
        entries_.resize(handle.slot + 1);
      }

      entries_[handle.slot] = Entry{std::move(value), handle.generation};
    }

    void erase(uint32_t slot) noexcept {
      if (slot < entries_.size()) {
        entries_[slot] = Entry{};
      }
    }
  };

}
