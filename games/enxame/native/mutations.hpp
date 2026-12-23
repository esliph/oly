#pragma once

#include <array>
#include <cstdint>
#include <utility>

#include "oly/ecs/component.hpp"
#include "workloads/s8w_waves.hpp"

namespace enxame {

  // Tags outside the schema on purpose: a type outside the .oly registers on its first componentId, so the schema does not need 64
  // declarations. For the same reason S8w cannot be saved.
  template <uint32_t Index>
  struct Mutation {};

  inline const std::array<oly::ecs::ComponentId, workloads::MutationPoolSize>& mutationIds() {
    static const std::array<oly::ecs::ComponentId, workloads::MutationPoolSize> ids = []<size_t... Indices>(std::index_sequence<Indices...>) {
      return std::array<oly::ecs::ComponentId, workloads::MutationPoolSize>{oly::ecs::componentId<Mutation<Indices>>()...};
    }(std::make_index_sequence<workloads::MutationPoolSize>());

    return ids;
  }

}
