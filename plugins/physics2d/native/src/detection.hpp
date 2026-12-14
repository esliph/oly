#pragma once

#include <span>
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

  struct DetectionScratch {
    ColliderSet colliders;
    UniformGrid grid;
    CandidateLists candidates;
    std::vector<ContactPair> touching;
  };

  inline bool pairKeyLess(const ContactPair& pair, const ContactPair& other) noexcept {
    const uint64_t firstKey = entityKey(pair.first);
    const uint64_t otherFirstKey = entityKey(other.first);

    return firstKey != otherFirstKey ? firstKey < otherFirstKey : entityKey(pair.second) < entityKey(other.second);
  }

  // Both sorted by (first, second) key. Linear merge: a pair only in current emits ContactBegan, only in previous ContactEnded.
  void emitChanges(std::span<const ContactPair> previous, std::span<const ContactPair> current, app::Events<ContactBegan>& began, app::Events<ContactEnded>& ended);
}
