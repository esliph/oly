#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <format>
#include <type_traits>

#include "detection.hpp"

namespace oly::physics2d {

  namespace {

    constexpr uint32_t ContactLayoutVersion = 1;

  }

  std::span<const ContactPair> Contacts::pairs() const noexcept {
    return pairs_;
  }

  bool Contacts::touching(ecs::Entity first, ecs::Entity second) const noexcept {
    const bool ordered = entityKey(first) < entityKey(second);
    const ContactPair wanted{ordered ? first : second, ordered ? second : first};

    return std::binary_search(pairs_.begin(), pairs_.end(), wanted, pairKeyLess);
  }

  void writeContacts(const Contacts& contacts, std::vector<std::byte>& bytes) {
    static_assert(std::has_unique_object_representations_v<ContactPair> && sizeof(ContactPair) == 4 * sizeof(uint32_t), "the pairs are saved as they are in memory: padding would reach the save");
    static_assert(std::endian::native == std::endian::little, "the pairs are saved as they are in memory: a big-endian host needs byte swaps");

    const std::span<const std::byte> version = std::as_bytes(std::span(&ContactLayoutVersion, 1));
    const std::span<const std::byte> pairs = std::as_bytes(contacts.pairs());

    bytes.insert(bytes.end(), version.begin(), version.end());
    bytes.insert(bytes.end(), pairs.begin(), pairs.end());
  }

  std::expected<Contacts, std::string> readContacts(std::span<const std::byte> bytes) {
    uint32_t version = 0;

    if (bytes.size() < sizeof version) {
      return std::unexpected(std::format("{} bytes are too few for the layout version", bytes.size()));
    }

    std::memcpy(&version, bytes.data(), sizeof version);

    if (version != ContactLayoutVersion) {
      return std::unexpected(std::format("layout version {} is not {}, the one this build reads", version, ContactLayoutVersion));
    }

    const std::span<const std::byte> pairBytes = bytes.subspan(sizeof version);

    if (pairBytes.size() % sizeof(ContactPair) != 0) {
      return std::unexpected(std::format("{} bytes are not a whole number of pairs of {} bytes", pairBytes.size(), sizeof(ContactPair)));
    }

    Contacts contacts;
    std::vector<ContactPair>& pairs = detail::ContactsAccess::pairs(contacts);

    pairs.resize(pairBytes.size() / sizeof(ContactPair));

    if (!pairBytes.empty()) {
      std::memcpy(pairs.data(), pairBytes.data(), pairBytes.size());
    }

    for (size_t index = 0; index < pairs.size(); ++index) {
      const bool sidesOrdered = entityKey(pairs[index].first) < entityKey(pairs[index].second);
      const bool followsPrevious = index == 0 || pairKeyLess(pairs[index - 1], pairs[index]);

      if (!sidesOrdered || !followsPrevious) {
        return std::unexpected(std::format("pair {} is out of order", index));
      }
    }

    return contacts;
  }

  void emitChanges(std::span<const ContactPair> previous, std::span<const ContactPair> current, app::Events<ContactBegan>& began, app::Events<ContactEnded>& ended) {
    size_t previousIndex = 0;
    size_t currentIndex = 0;

    while (previousIndex < previous.size() || currentIndex < current.size()) {
      const bool onlyInPrevious = currentIndex == current.size() || (previousIndex < previous.size() && pairKeyLess(previous[previousIndex], current[currentIndex]));

      if (onlyInPrevious) {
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
