#include "streaming.hpp"

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "chunk_streaming.hpp"
#include "oly/core/assert.hpp"
#include "oly/core/identity.hpp"
#include "oly/core/stable_id.hpp"
#include "s7_streaming.hpp"

namespace enxame {
  namespace {
    bool coordinateLess(const ChunkCoordinate& left, const ChunkCoordinate& right) {
      return left.y != right.y ? left.y < right.y : left.x < right.x;
    }

    template <class Visit>
    void forEachChunkOfThePath(Visit&& visit) {
      const CameraPath path;

      for (uint32_t step = 0; step < workloads::S7StepsPerLap; ++step) {
        const auto [cameraX, cameraY] = path.positionAt(step);

        for (const ChunkCoordinate coordinate : chunksNear(cameraX, cameraY, workloads::S7Horde.tileSize, workloads::S7Radius)) {
          visit(coordinate);
        }
      }
    }

    bool readAt(std::FILE* file, uint32_t position, std::span<std::byte> destination) {
      return std::fseek(file, static_cast<long>(position), SEEK_SET) == 0 && std::fread(destination.data(), 1, destination.size(), file) == destination.size();
    }
  }

  NaiveChunkStore::NaiveChunkStore(std::string directory)
    : directory_(std::move(directory)) {}

  bool NaiveChunkStore::contains(ChunkCoordinate coordinate) const {
    return chunks_.contains({coordinate.y, coordinate.x});
  }

  void NaiveChunkStore::load(ChunkCoordinate coordinate) {
    const std::string path = (std::filesystem::path(directory_) / regionPath(coordinate)).string();
    const Key region{coordinate.y / static_cast<int32_t>(workloads::S7RegionChunks), coordinate.x / static_cast<int32_t>(workloads::S7RegionChunks)};
    std::unique_ptr<std::FILE, FileCloser>& file = regionFiles_[region];

    if (!file) {
      file.reset(std::fopen(path.c_str(), "rb"));
    }

    OLY_ASSERT(file != nullptr, "NaiveChunkStore::load chunk=(%d, %d) type=ChunkData: cannot open %s", coordinate.x, coordinate.y, path.c_str());

    std::byte indexEntry[8];
    [[maybe_unused]] const bool indexRead = readAt(file.get(), regionEntryPosition(regionEntry(coordinate)), indexEntry);
    OLY_ASSERT(indexRead, "NaiveChunkStore::load chunk=(%d, %d) type=ChunkData: cannot read the index of %s", coordinate.x, coordinate.y, path.c_str());

    const std::optional<RegionEntry> entry = decodeRegionEntry(indexEntry);
    OLY_ASSERT(entry.has_value(), "NaiveChunkStore::load chunk=(%d, %d) type=ChunkData: bad index entry in %s", coordinate.x, coordinate.y, path.c_str());

    std::vector<std::byte> payload(entry->size);
    [[maybe_unused]] const bool payloadRead = readAt(file.get(), entry->offset, payload);
    OLY_ASSERT(payloadRead, "NaiveChunkStore::load chunk=(%d, %d) type=ChunkData: cannot read the payload of %s", coordinate.x, coordinate.y, path.c_str());

    std::optional<ChunkData> chunk = decodeChunk(payload);
    OLY_ASSERT(chunk.has_value(), "NaiveChunkStore::load chunk=(%d, %d) type=ChunkData: malformed payload in %s", coordinate.x, coordinate.y, path.c_str());

    chunks_.emplace(Key{coordinate.y, coordinate.x}, std::move(*chunk));
  }

  void NaiveChunkStore::retainOnly(std::span<const ChunkCoordinate> sortedKept) {
    std::erase_if(chunks_, [&](const auto& item) {
      return !std::binary_search(sortedKept.begin(), sortedKept.end(), ChunkCoordinate{item.first.second, item.first.first}, coordinateLess);
    });
  }

  void NaiveChunkStore::clear() {
    chunks_.clear();
  }

  bool ChunkLeases::contains(ChunkCoordinate coordinate) const {
    return handles_.contains({coordinate.y, coordinate.x});
  }

  void ChunkLeases::add(ChunkCoordinate coordinate, oly::assets::Handle<game::Chunk> handle) {
    handles_.emplace(Key{coordinate.y, coordinate.x}, handle);
  }

  void ChunkLeases::releaseOutside(std::span<const ChunkCoordinate> sortedKept, oly::app::Commands& commands) {
    std::erase_if(handles_, [&](const auto& item) {
      const bool left = !std::binary_search(sortedKept.begin(), sortedKept.end(), ChunkCoordinate{item.first.second, item.first.first}, coordinateLess);

      if (left) {
        commands.release(item.second);
      }

      return left;
    });
  }

  void ChunkLeases::releaseAll(oly::assets::AssetServer& server) {
    for (const auto& [key, handle] : handles_) {
      server.release(handle.untyped);
    }

    handles_.clear();
  }

  std::string chunkPath(ChunkCoordinate coordinate) {
    return regionPath(coordinate) + "#" + std::to_string(regionEntry(coordinate));
  }

  size_t liveChunkCount(const oly::assets::AssetServer& server) {
    const oly::core::StableId chunkType = oly::core::stableIdOf(oly::core::Identity<game::Chunk>::qualifiedName);
    const std::vector<oly::assets::LiveAsset> live = server.liveAssets();

    return static_cast<size_t>(std::count_if(live.begin(), live.end(), [&](const oly::assets::LiveAsset& asset) { return asset.type == chunkType; }));
  }

  void loadEveryChunkOfThePath(NaiveChunkStore& store) {
    forEachChunkOfThePath([&](ChunkCoordinate coordinate) {
      if (!store.contains(coordinate)) {
        store.load(coordinate);
      }
    });
  }

  void loadEveryChunkOfThePath(oly::assets::AssetServer& server, ChunkLeases& leases) {
    forEachChunkOfThePath([&](ChunkCoordinate coordinate) {
      if (!leases.contains(coordinate)) {
        leases.add(coordinate, server.load<game::Chunk>(chunkPath(coordinate)));
      }
    });

    server.waitForLoads();
  }

  void moveCameraOnPath(oly::app::Res<oly::camera2d::Camera> camera, oly::app::Res<CameraPathCursor> cursor) {
    const auto [cameraX, cameraY] = CameraPath().positionAt(cursor->step++);
    camera->x = cameraX;
    camera->y = cameraY;
  }

  void streamChunksNaive(oly::app::Res<const oly::camera2d::Camera> camera, oly::app::Res<NaiveChunkStore> store) {
    const std::vector<ChunkCoordinate> wanted = chunksNear(camera->x, camera->y, workloads::S7Horde.tileSize, workloads::S7Radius);

    for (const ChunkCoordinate coordinate : wanted) {
      if (!store->contains(coordinate)) {
        store->load(coordinate);
      }
    }

    if (store->releasing()) {
      store->retainOnly(wanted);
    }
  }

  void streamChunks(oly::app::Res<const oly::camera2d::Camera> camera, oly::app::Res<oly::assets::AssetServer> server, oly::app::Res<ChunkLeases> leases, oly::app::Commands commands) {
    const std::vector<ChunkCoordinate> wanted = chunksNear(camera->x, camera->y, workloads::S7Horde.tileSize, workloads::S7Radius);

    for (const ChunkCoordinate coordinate : wanted) {
      if (!leases->contains(coordinate)) {
        leases->add(coordinate, server->load<game::Chunk>(chunkPath(coordinate)));
      }
    }

    if (leases->releasing()) {
      leases->releaseOutside(wanted, commands);
    }
  }
}
