#include <algorithm>
#include <cstdint>

#include "oly/physics2d/plugin.hpp"

namespace oly::physics2d {
  namespace {
    uint64_t entityKey(ecs::Entity entity) noexcept {
      return (uint64_t(entity.index) << 32) | entity.generation;
    }

    bool keyLess(const ContactPair& pair, const ContactPair& other) noexcept {
      const uint64_t firstKey = entityKey(pair.first);
      const uint64_t otherFirstKey = entityKey(other.first);

      return firstKey != otherFirstKey ? firstKey < otherFirstKey : entityKey(pair.second) < entityKey(other.second);
    }
  }

  std::span<const ContactPair> Contacts::pairs() const noexcept {
    return pairs_;
  }

  bool Contacts::touching(ecs::Entity first, ecs::Entity second) const noexcept {
    const bool ordered = entityKey(first) < entityKey(second);
    const ContactPair wanted{ordered ? first : second, ordered ? second : first};

    return std::binary_search(pairs_.begin(), pairs_.end(), wanted, keyLess);
  }
}
