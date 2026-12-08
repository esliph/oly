#pragma once

#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <utility>

#include "chunk_format.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/camera2d/plugin.hpp"

namespace enxame {
  struct FileCloser {
    void operator()(std::FILE* file) const {
      std::fclose(file);
    }
  };

  // S7's baseline: every chunk is read from its region file with plain file calls, inside the step that asks for it.
  class NaiveChunkStore {
   private:
    using Key = std::pair<int32_t, int32_t>; // (y, x): the order of chunksNear

    std::string directory_;
    std::map<Key, ChunkData> chunks_;
    std::map<Key, std::unique_ptr<std::FILE, FileCloser>> regionFiles_;
    bool releasing_ = true;

   public:
    explicit NaiveChunkStore(std::string directory);

    bool contains(ChunkCoordinate coordinate) const;
    void load(ChunkCoordinate coordinate); // OLY_ASSERT when the region file or the chunk is unreadable
    void retainOnly(std::span<const ChunkCoordinate> sortedKept);
    void clear();

    size_t liveChunks() const {
      return chunks_.size();
    }

    // The resident segment holds every chunk of the path and releases none.
    void setReleasing(bool releasing) {
      releasing_ = releasing;
    }

    bool releasing() const {
      return releasing_;
    }
  };

  struct CameraPathCursor {
    uint32_t step = 0;
  };

  // Loads, before the clock, every chunk within the radius of any point of the path.
  void loadEveryChunkOfThePath(NaiveChunkStore& store);

  void moveCameraOnPath(oly::app::Res<oly::camera2d::Camera> camera, oly::app::Res<CameraPathCursor> cursor);
  void streamChunksNaive(oly::app::Res<const oly::camera2d::Camera> camera, oly::app::Res<NaiveChunkStore> store);
}
