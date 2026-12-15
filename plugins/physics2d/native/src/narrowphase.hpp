#pragma once

#include <vector>

#include "broadphase.hpp"
#include "collider_set.hpp"
#include "oly/physics2d/plugin.hpp"

namespace oly::physics2d {
  // Appends each candidate that shapes2d::overlaps accepts, first/second ordered by entity key, unsorted.
  void collectTouching(const ColliderSet& colliders, const CandidateLists& candidates, std::vector<ContactPair>& touching);
}
