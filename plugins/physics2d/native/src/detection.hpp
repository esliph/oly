#pragma once

#include <cstddef>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include "broadphase.hpp"
#include "collider_set.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/physics2d/plugin.hpp"
#include "oly/physics2d/schema.generated.hpp"

namespace oly::physics2d {

  namespace detail {

    class ContactsAccess {
     public:
      static std::vector<ContactPair>& pairs(Contacts& contacts) noexcept {
        return contacts.pairs_;
      }
    };

  }

  struct TouchingPair {
    ContactPair pair;
    uint32_t first; // collider index of pair.first
    uint32_t second; // collider index of pair.second
  };

  struct DetectionScratch {
    CandidateLists candidates;
    std::vector<TouchingPair> touching;
    std::vector<ContactPair> pairs;
  };

  inline bool pairKeyLess(const ContactPair& pair, const ContactPair& other) noexcept {
    const uint64_t firstKey = entityKey(pair.first);
    const uint64_t otherFirstKey = entityKey(other.first);

    return firstKey != otherFirstKey ? firstKey < otherFirstKey : entityKey(pair.second) < entityKey(other.second);
  }

  // The bytes of the contacts in a save, all u32 little-endian: the layout version, 1, then the pairs in order, each as
  // first.index, first.generation, second.index and second.generation. Another layout is a new version.
  void writeContacts(const Contacts& contacts, std::vector<std::byte>& bytes);
  std::expected<Contacts, std::string> readContacts(std::span<const std::byte> bytes);

  // Both sorted by (first, second) key. Linear merge: a pair only in current emits ContactBegan, only in previous ContactEnded.
  void emitChanges(std::span<const ContactPair> previous, std::span<const ContactPair> current, app::Events<ContactBegan>& began, app::Events<ContactEnded>& ended);

}
