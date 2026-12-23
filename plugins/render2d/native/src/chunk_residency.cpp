#include "chunk_residency.hpp"

namespace oly::render2d::detail {

  void ChunkResidency::plan(const DrawList& front, Statistics& statistics) {
    uploads_.clear();
    frees_.clear();

    for (uint32_t index = 0; index < front.chunks.size(); ++index) {
      const ExtractedChunk& chunk = front.chunks[index];
      const auto [found, added] = residents_.try_emplace(entityKey(chunk.entity), Resident{chunk.entity, chunk.version});

      if (added || found->second.version != chunk.version) {
        found->second.version = chunk.version;
        uploads_.push_back(index);
      }
    }

    std::erase_if(residents_, [&](const auto& resident) {
      if (front.chunkOfEntity.contains(resident.first)) {
        return false;
      }

      frees_.push_back(resident.second.entity);

      return true;
    });

    statistics.sprites = static_cast<uint32_t>(front.sprites.size());
    statistics.chunksUploaded = static_cast<uint32_t>(uploads_.size());
    statistics.bytesUploaded = static_cast<uint64_t>(uploads_.size()) * ChunkTiles * sizeof(uint16_t);
    statistics.chunksFreed = static_cast<uint32_t>(frees_.size());
    statistics.residentChunks = static_cast<uint32_t>(residents_.size());
    statistics.renderNanoseconds = 0;
  }

}
