#pragma once

#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

#include "draw_list.hpp"

namespace oly::render2d::detail {

  class ChunkResidency {
   private:
    struct Resident {
      ecs::Entity entity;
      uint64_t version;
    };

    std::unordered_map<uint64_t, Resident> residents_; // keyed by entityKey
    std::vector<uint32_t> uploads_;
    std::vector<ecs::Entity> frees_;

   public:
    void plan(const DrawList& front, Statistics& statistics);

    // Indices into the chunks of the DrawList the last plan read.
    std::span<const uint32_t> uploads() const noexcept {
      return uploads_;
    }

    std::span<const ecs::Entity> frees() const noexcept {
      return frees_;
    }
  };

}
