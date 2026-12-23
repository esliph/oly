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
#include "oly/assets/server.hpp"
#include "oly/camera2d/plugin.hpp"
#include "schema.generated.hpp"

namespace enxame {

  struct FileCloser {
    static void operator()(std::FILE* file) {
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

  // The owner lease of each chunk streamChunks keeps, by coordinate.
  class ChunkLeases {
   private:
    using Key = std::pair<int32_t, int32_t>; // (y, x): the order of chunksNear

    std::map<Key, oly::assets::Handle<game::Chunk>> handles_;
    bool releasing_ = true;

   public:
    bool contains(ChunkCoordinate coordinate) const;
    void add(ChunkCoordinate coordinate, oly::assets::Handle<game::Chunk> handle);
    void releaseOutside(std::span<const ChunkCoordinate> sortedKept, oly::app::Commands& commands);
    // Between frames: the chunks are freed at the server's next apply point.
    void releaseAll(oly::assets::AssetServer& server);

    // The resident segment holds every chunk of the path and releases none.
    void setReleasing(bool releasing) {
      releasing_ = releasing;
    }

    bool releasing() const {
      return releasing_;
    }
  };

  // "<region file>#<entry>": the loader reads only that entry's bytes of the region file.
  std::string chunkPath(ChunkCoordinate coordinate);

  // The live game::Chunk assets, counting the leases staged since the last apply point.
  size_t liveChunkCount(const oly::assets::AssetServer& server);

  struct CameraPathCursor {
    uint32_t step = 0;
  };

  // Loads, before the clock, every chunk within the radius of any point of the path.
  void loadEveryChunkOfThePath(NaiveChunkStore& store);
  // The same through the server, waiting for every load and its dependencies.
  void loadEveryChunkOfThePath(oly::assets::AssetServer& server, ChunkLeases& leases);

  void moveCameraOnPath(oly::app::Res<oly::camera2d::Camera> camera, oly::app::Res<CameraPathCursor> cursor);
  void streamChunksNaive(oly::app::Res<const oly::camera2d::Camera> camera, oly::app::Res<NaiveChunkStore> store);
  // Loads the chunks of chunksNear the camera that it holds no lease of, in row order, and releases those that left.
  void streamChunks(oly::app::Res<const oly::camera2d::Camera> camera, oly::app::Res<oly::assets::AssetServer> server, oly::app::Res<ChunkLeases> leases, oly::app::Commands commands);

}
