#include <algorithm>
#include <cstdint>

#include "detection.hpp"

namespace oly::physics2d {
  std::span<const ContactPair> Contacts::pairs() const noexcept {
    return pairs_;
  }

  bool Contacts::touching(ecs::Entity first, ecs::Entity second) const noexcept {
    const bool ordered = entityKey(first) < entityKey(second);
    const ContactPair wanted{ordered ? first : second, ordered ? second : first};

    return std::binary_search(pairs_.begin(), pairs_.end(), wanted, pairKeyLess);
  }

  void emitChanges(std::span<const ContactPair> previous, std::span<const ContactPair> current, app::Events<ContactBegan>& began, app::Events<ContactEnded>& ended) {
    size_t previousIndex = 0;
    size_t currentIndex = 0;

    while (previousIndex < previous.size() || currentIndex < current.size()) {
      if (currentIndex == current.size() || (previousIndex < previous.size() && pairKeyLess(previous[previousIndex], current[currentIndex]))) {
        ended.emit(ContactEnded{previous[previousIndex].first, previous[previousIndex].second});
        ++previousIndex;
      } else if (previousIndex == previous.size() || pairKeyLess(current[currentIndex], previous[previousIndex])) {
        began.emit(ContactBegan{current[currentIndex].first, current[currentIndex].second});
        ++currentIndex;
      } else {
        ++previousIndex;
        ++currentIndex;
      }
    }
  }
}
