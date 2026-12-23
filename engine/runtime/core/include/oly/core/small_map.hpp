#pragma once

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

#include "oly/core/assert.hpp"

namespace oly::core {

  // Map as a vector sorted by key: good for few elements and in-order traversal.
  template <class K, class V>
  class SmallMap {
   public:
    using value_type = std::pair<K, V>;

   private:
    std::vector<value_type> items_;

   public:
    auto* find(this auto& self, K key) noexcept {
      const auto it = self.lowerBound(key);
      return (it != self.items_.end() && it->first == key) ? &it->second : nullptr;
    }

    // May invalidate earlier references.
    V& insert(K key, V value) {
      auto it = lowerBound(key);

      OLY_ASSERT(it == items_.end() || it->first != key, "SmallMap::insert duplicate key");

      it = items_.insert(it, value_type(key, std::move(value)));

      return it->second;
    }

    // Returns whether the key was there. Invalidates iterators and references after the key.
    bool erase(K key) {
      const auto it = lowerBound(key);

      if (it == items_.end() || it->first != key) {
        return false;
      }

      items_.erase(it);

      return true;
    }

    size_t size() const noexcept {
      return items_.size();
    }
    auto begin(this auto& self) noexcept {
      return self.items_.begin();
    }
    auto end(this auto& self) noexcept {
      return self.items_.end();
    }
    size_t capacityBytes() const noexcept {
      return items_.capacity() * sizeof(value_type);
    }

   private:
    auto lowerBound(this auto& self, K key) noexcept {
      return std::lower_bound(self.items_.begin(), self.items_.end(), key, [](const value_type& item, K target) static { return item.first < target; });
    }
  };

}
