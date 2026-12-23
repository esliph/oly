#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <unordered_map>

#include "draw_list.hpp"

namespace oly::render2d::detail {

  // One ledger for both instances of the DrawList: the back one is two extractions old, so the same edit shows up as
  // Changed in both. A version per instance would differ between them and the chunk would be uploaded every frame.
  class ChunkVersions {
   private:
    struct Entry {
      uint64_t version;
      std::array<uint16_t, ChunkTiles> tiles;
    };

    std::unordered_map<uint64_t, Entry> entries_;
    uint64_t counter_ = 0;

   public:
    uint64_t versionOf(ecs::Entity entity, std::span<const uint16_t, ChunkTiles> tiles);
    void forgetAllExcept(const DrawList& drawList);
  };

}
