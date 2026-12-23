#include "asset_writer.hpp"

#include <cstddef>
#include <cstdio>
#include <memory>
#include <span>
#include <system_error>
#include <vector>

#include "chunk_format.hpp"
#include "s7_streaming.hpp"
#include "streaming.hpp"

namespace enxame {

  namespace {

    bool writeFile(const std::filesystem::path& path, std::span<const std::byte> bytes) {
      std::unique_ptr<std::FILE, FileCloser> file(std::fopen(path.string().c_str(), "wb"));

      if (!file) {
        std::fprintf(stderr, "enxame: cannot write %s\n", path.string().c_str());
        return false;
      }

      const bool writeFailed = std::fwrite(bytes.data(), 1, bytes.size(), file.get()) != bytes.size();
      const bool closeFailed = std::fclose(file.release()) != 0;

      if (writeFailed || closeFailed) {
        std::fprintf(stderr, "enxame: cannot write %s\n", path.string().c_str());
        return false;
      }

      return true;
    }

    std::vector<std::byte> encodeRegionOf(uint64_t seed, int32_t regionX, int32_t regionY) {
      const int32_t side = static_cast<int32_t>(workloads::S7RegionChunks);

      std::vector<std::vector<std::byte>> payloads;
      payloads.reserve(static_cast<size_t>(side) * side);

      for (int32_t row = 0; row < side; ++row) {
        for (int32_t column = 0; column < side; ++column) {
          const ChunkData chunk = generateChunk(seed, {regionX * side + column, regionY * side + row});

          payloads.push_back(encodeChunk(chunk));
        }
      }

      return encodeRegion(payloads);
    }

  }

  bool writeAssets(const std::filesystem::path& directory, uint64_t seed) {
    std::error_code error;
    std::filesystem::create_directories(directory, error);

    if (error) {
      std::fprintf(stderr, "enxame: cannot create %s\n", directory.string().c_str());
      return false;
    }

    const int32_t regionsPerSide = static_cast<int32_t>(workloads::S7MapChunks / workloads::S7RegionChunks);

    for (int32_t regionY = 0; regionY < regionsPerSide; ++regionY) {
      for (int32_t regionX = 0; regionX < regionsPerSide; ++regionX) {
        const ChunkCoordinate first{regionX * static_cast<int32_t>(workloads::S7RegionChunks), regionY * static_cast<int32_t>(workloads::S7RegionChunks)};

        if (!writeFile(directory / regionPath(first), encodeRegionOf(seed, regionX, regionY))) {
          return false;
        }
      }
    }

    const TilesetData tileset{{0, 1}, "enxame.atlas"};

    const uint16_t half = 16;
    const AtlasData atlas{{{0, 0, half, half}, {half, 0, half, half}, {0, half, half, half}, {half, half, half, half}}, makeQuadrantBitmap(2 * half)};

    return writeFile(directory / "enxame.tileset", encodeTileset(tileset)) && writeFile(directory / "enxame.atlas", encodeAtlas(atlas));
  }

}
