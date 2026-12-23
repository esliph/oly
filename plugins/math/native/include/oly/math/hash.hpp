#pragma once

#include <cstdint>

#include "oly/ecs/entity.hpp"
#include "oly/math/random.hpp"

namespace oly::math {

  inline float hashUnit(uint64_t key) {
    return detail::unitOf(detail::scramble(key));
  }

  // The index and the generation, which a restore keeps, so an entity hashes the same after a load.
  inline float hashUnit(ecs::Entity entity, uint64_t salt) {
    const uint64_t identity = (static_cast<uint64_t>(entity.index) << 32) | entity.generation;

    return hashUnit(detail::scramble(identity) + salt);
  }

}
