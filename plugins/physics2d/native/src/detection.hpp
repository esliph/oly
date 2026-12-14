#pragma once

#include <vector>

#include "broadphase.hpp"
#include "collider_set.hpp"
#include "oly/physics2d/plugin.hpp"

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
}
