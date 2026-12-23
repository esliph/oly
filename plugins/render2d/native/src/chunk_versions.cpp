#include "chunk_versions.hpp"

#include <algorithm>

namespace oly::render2d::detail {

  uint64_t ChunkVersions::versionOf(ecs::Entity entity, std::span<const uint16_t, ChunkTiles> tiles) {
    const auto [found, added] = entries_.try_emplace(entityKey(entity));
    Entry& entry = found->second;

    if (added || !std::equal(tiles.begin(), tiles.end(), entry.tiles.begin())) {
      entry.version = ++counter_;
      std::copy(tiles.begin(), tiles.end(), entry.tiles.begin());
    }

    return entry.version;
  }

  void ChunkVersions::forgetAllExcept(const DrawList& drawList) {
    std::erase_if(entries_, [&](const auto& entry) { return !drawList.chunkOfEntity.contains(entry.first); });
  }

}
