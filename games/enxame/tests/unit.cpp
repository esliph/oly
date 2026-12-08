#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "chunk_format.hpp"
#include "chunk_streaming.hpp"
#include "flow_field.hpp"
#include "hashing.hpp"
#include "random.hpp"
#include "s7_streaming.hpp"
#include "spatial_hash.hpp"
#include "statistics.hpp"
#include "tile_map.hpp"

namespace {
  int failures = 0;

  void check(bool condition, const char* description) {
    if (!condition) {
      std::fprintf(stderr, "FAIL %s\n", description);
      ++failures;
    }
  }

  uint32_t countWithin(const enxame::SpatialHash& hash, float x, float y, float radius, std::vector<uint32_t>* visited = nullptr) {
    uint32_t count = 0;

    hash.forEachWithin(x, y, radius, [&](oly::ecs::Entity entity, float, float) {
      if (visited != nullptr) {
        visited->push_back(entity.index);
      }

      ++count;
    });

    return count;
  }

  void chunksNearClipsToTheMapAndKeepsRowOrder() {
    const std::vector<enxame::ChunkCoordinate> chunks = enxame::chunksNear(0.0f, 0.0f, 1.0f, 3);

    check(chunks.size() == 16, "chunksNear: the corner keeps 4 x 4 chunks");
    check(chunks.front().x == 0 && chunks.front().y == 0, "chunksNear: the first chunk is the map's origin");
    check(chunks.back().x == 3 && chunks.back().y == 3, "chunksNear: the last chunk is the farthest corner");
    check(chunks[1].x == 1 && chunks[4].y == 1, "chunksNear: sorted by y, then x");
  }

  void chunksNearInsideTheMapHasTheWholeSquare() {
    const float tileSize = enxame::workloads::S7Horde.tileSize;
    const float middle = 1024.0f * tileSize;

    const std::vector<enxame::ChunkCoordinate> chunks = enxame::chunksNear(middle, middle, tileSize, enxame::workloads::S7Radius);

    check(chunks.size() == 49, "chunksNear: radius 3 is the 7 x 7 square");
  }

  void aChunkSurvivesEncodeAndDecode() {
    const enxame::ChunkData chunk = enxame::generateChunk(7, {12, 5});

    const std::optional<enxame::ChunkData> decoded = enxame::decodeChunk(enxame::encodeChunk(chunk));

    check(decoded.has_value(), "decodeChunk: a whole payload decodes");
    check(decoded && decoded->layers == chunk.layers, "decodeChunk: the layers survive");
    check(decoded && decoded->deposits == chunk.deposits, "decodeChunk: the deposits survive");
    check(decoded && decoded->openness == chunk.openness, "decodeChunk: the openness lookup is rebuilt equal to the generated one");
  }

  void opennessCountsTheUnblockedTilesWithinTheRadius() {
    const enxame::ChunkData chunk = enxame::generateChunk(7, {12, 5});
    constexpr int32_t side = static_cast<int32_t>(enxame::workloads::S7ChunkTiles);
    constexpr int32_t radius = static_cast<int32_t>(enxame::workloads::S7OpennessRadius);
    bool same = chunk.openness.size() == static_cast<size_t>(side * side);

    for (int32_t row = 0; same && row < side; ++row) {
      for (int32_t column = 0; column < side; ++column) {
        uint32_t expected = 0;

        for (int32_t otherRow = std::max(0, row - radius); otherRow <= std::min(side - 1, row + radius); ++otherRow) {
          for (int32_t otherColumn = std::max(0, column - radius); otherColumn <= std::min(side - 1, column + radius); ++otherColumn) {
            expected += chunk.layers[static_cast<size_t>(otherRow * side + otherColumn) * 4] == 0 ? 1 : 0;
          }
        }

        same = same && chunk.openness[static_cast<size_t>(row * side + column)] == expected;
      }
    }

    check(same, "generateChunk: openness is the count of unblocked tiles within the Chebyshev radius, clipped to the chunk");
  }

  void decodeChunkRefusesATruncatedPayload() {
    const std::vector<std::byte> bytes = enxame::encodeChunk(enxame::generateChunk(7, {12, 5}));

    const std::optional<enxame::ChunkData> cut = enxame::decodeChunk(std::span<const std::byte>(bytes).first(bytes.size() - 1));
    const std::optional<enxame::ChunkData> empty = enxame::decodeChunk({});

    check(!cut.has_value(), "decodeChunk: a payload one byte short is refused");
    check(!empty.has_value(), "decodeChunk: an empty payload is refused");
  }

  void theTerrainLayerIsTheSeedsMap() {
    constexpr uint64_t seed = 7;
    uint64_t state = seed;
    const enxame::TileMap map = enxame::TileMap::generate(enxame::workloads::S7MapTiles, enxame::workloads::S7MapTiles, enxame::workloads::S7Horde.tileSize, enxame::workloads::S7Horde.obstacleRate, state);
    bool same = true;

    for (const enxame::ChunkCoordinate coordinate : {enxame::ChunkCoordinate{0, 0}, {12, 5}, {32, 32}, {31, 32}, {63, 63}}) {
      const enxame::ChunkData chunk = enxame::generateChunk(seed, coordinate);

      for (uint32_t row = 0; row < enxame::workloads::S7ChunkTiles; ++row) {
        for (uint32_t column = 0; column < enxame::workloads::S7ChunkTiles; ++column) {
          const enxame::TilePosition tile{coordinate.x * 32 + static_cast<int32_t>(column), coordinate.y * 32 + static_cast<int32_t>(row)};
          const uint16_t terrain = chunk.layers[(row * enxame::workloads::S7ChunkTiles + column) * 4];
          same = same && (terrain == 1) == map.blocked(tile);
        }
      }
    }

    check(same, "generateChunk: the terrain layer is TileMap::generate's blocked flag");
  }

  void theCameraPathClosesAfterOneLap() {
    const enxame::CameraPath path;

    check(path.positionAt(0) == path.positionAt(enxame::workloads::S7StepsPerLap), "CameraPath: a lap closes the path");
    check(path.positionAt(0) != path.positionAt(1), "CameraPath: the camera moves every step");
    check(path.positionAt(enxame::workloads::S7StepsPerLap / 4) == std::make_pair(1792.0f * 8.0f, 256.0f * 8.0f), "CameraPath: the first corner");
  }

  void aRegionEntryNamesItsFile() {
    check(enxame::regionPath({12, 5}) == "r.0.0.region", "regionPath: chunk (12, 5) is in region (0, 0)");
    check(enxame::regionPath({17, 40}) == "r.1.2.region", "regionPath: chunk (17, 40) is in region (1, 2)");
    check(enxame::regionEntry({17, 40}) == 8 * 16 + 1, "regionEntry: row-major in the region");
  }

  void randomFollowsSplitMix64() {
    uint64_t state = 0;

    const uint64_t first = enxame::nextU64(state);
    const uint64_t second = enxame::nextU64(state);

    check(first == 0xe220a8397b1dcdafull, "nextU64 from state 0: first value is SplitMix64's");
    check(second == 0x6e789e6aa1b965f4ull, "nextU64 from state 0: second value is SplitMix64's");
  }

  void blockRefusesOutsideBaseAndBlockedTiles() {
    enxame::TileMap map(5, 5, 8.0f, {2, 2});

    const bool first = map.block({0, 0});
    const bool again = map.block({0, 0});
    const bool base = map.block({2, 2});
    const bool outside = map.block({5, 0});

    check(first && map.blocked({0, 0}), "block: a free tile becomes blocked");
    check(!again && !base && !outside, "block: blocked, base and outside tiles are refused");
    check(map.version() == 1, "block: only the accepted call bumps the version");
  }

  void flowFieldOnAnOpenMapGoesDiagonally() {
    enxame::TileMap map(5, 5, 8.0f, {2, 2});
    enxame::FlowField field;

    field.build(map);

    check(field.distance({0, 0}) == 2, "open map: corner is 2 steps from the base");
    check(field.direction({0, 0}).x == 1 && field.direction({0, 0}).y == 1, "open map: corner points diagonally");
    check(field.direction({2, 2}).x == 0 && field.direction({2, 2}).y == 0, "open map: base has no direction");
  }

  void flowFieldDoesNotCutCorners() {
    enxame::TileMap map(5, 5, 8.0f, {2, 2});
    map.block({1, 2});
    map.block({2, 1});
    enxame::FlowField field;

    field.build(map);

    check(field.distance({1, 1}) == 6, "walls: (1, 1) goes around, 6 steps");
    check(field.direction({1, 1}).x == 0 && field.direction({1, 1}).y == -1, "walls: (1, 1) points north first");
    check(field.distance({2, 1}) == enxame::FlowField::Unreachable, "walls: a blocked tile is unreachable");
  }

  void flowFieldMarksEnclosedTilesUnreachable() {
    enxame::TileMap map(5, 5, 8.0f, {2, 2});
    map.block({0, 1});
    map.block({1, 0});
    map.block({1, 1});
    enxame::FlowField field;

    field.build(map);

    check(field.distance({0, 0}) == enxame::FlowField::Unreachable, "enclosed: (0, 0) is unreachable");
    check(field.direction({0, 0}).x == 0 && field.direction({0, 0}).y == 0, "enclosed: (0, 0) has no direction");
    check(field.builtVersion() == map.version(), "enclosed: the field records the map version");
  }

  void spatialHashFindsPointsWithinRadius() {
    enxame::SpatialHash hash(0.0f, 0.0f, 32.0f, 32.0f, 8.0f);
    const std::vector<oly::ecs::Entity> entities{{1, 0}, {2, 0}, {3, 0}};
    const std::vector<float> xs{1.0f, 5.0f, 20.0f};
    const std::vector<float> ys{1.0f, 5.0f, 20.0f};

    hash.rebuild(entities, xs, ys);
    std::vector<uint32_t> visited;
    const uint32_t count = countWithin(hash, 0.0f, 0.0f, 8.0f, &visited);

    check(hash.size() == 3, "hash: size counts the rebuilt entries");
    check(count == 2, "hash: a query visits the two points within the radius");
    check(visited == std::vector<uint32_t>({1, 2}), "hash: the visited points are the first two");
  }

  void spatialHashClampsOutsidePoints() {
    enxame::SpatialHash hash(0.0f, 0.0f, 32.0f, 32.0f, 8.0f);
    const std::vector<oly::ecs::Entity> entities{{1, 0}};
    const std::vector<float> xs{-10.0f};
    const std::vector<float> ys{40.0f};

    hash.rebuild(entities, xs, ys);
    const uint32_t count = countWithin(hash, -10.0f, 40.0f, 1.0f);

    check(count == 1, "hash: a point outside the area is found at its real position");
  }

  void spatialHashEmptyRebuild() {
    enxame::SpatialHash hash(0.0f, 0.0f, 32.0f, 32.0f, 8.0f);

    hash.rebuild({}, {}, {});
    const uint32_t count = countWithin(hash, 0.0f, 0.0f, 100.0f);

    check(hash.size() == 0, "hash: an empty rebuild has size 0");
    check(count == 0, "hash: a query over an empty hash visits nothing");
  }

  void percentileIsNearestRank() {
    std::vector<uint64_t> unsorted{5, 1, 3, 2, 4};
    std::vector<uint64_t> ten{1, 2, 3, 4, 5, 6, 7, 8, 9, 10};

    const uint64_t median = enxame::percentile(unsorted, 50.0);
    const uint64_t high = enxame::percentile(unsorted, 99.0);
    const uint64_t maximum = enxame::percentile(unsorted, 100.0);
    const uint64_t tenMedian = enxame::percentile(ten, 50.0);
    const uint64_t tenHigh = enxame::percentile(ten, 99.0);

    check(median == 3 && high == 5 && maximum == 5, "percentile: {5,1,3,2,4} gives p50 3, p99 5, p100 5");
    check(tenMedian == 5 && tenHigh == 10, "percentile: 1..10 gives p50 5 and p99 10");
  }

  void fnv1aMatchesTheReference() {
    const uint64_t hash = enxame::fnv1a(enxame::FnvOffsetBasis, "a", 1);

    check(hash == 0xaf63dc4c8601ec8cull, "fnv1a: \"a\" matches the reference value");
  }

  void generateKeepsTheBaseFree() {
    uint64_t full = 7;
    uint64_t none = 7;

    const enxame::TileMap blocked = enxame::TileMap::generate(7, 7, 8.0f, 1.0f, full);
    const enxame::TileMap open = enxame::TileMap::generate(7, 7, 8.0f, 0.0f, none);

    bool baseAndNeighboursFree = true;
    bool othersBlocked = true;
    bool openFree = true;

    for (int32_t y = 0; y < 7; ++y) {
      for (int32_t x = 0; x < 7; ++x) {
        const bool nearBase = x >= 2 && x <= 4 && y >= 2 && y <= 4;

        baseAndNeighboursFree = baseAndNeighboursFree && (!nearBase || !blocked.blocked({x, y}));
        othersBlocked = othersBlocked && (nearBase || blocked.blocked({x, y}));
        openFree = openFree && !open.blocked({x, y});
      }
    }

    check(baseAndNeighboursFree, "generate: the base and its 8 neighbours stay free at rate 1");
    check(othersBlocked, "generate: every other tile is blocked at rate 1");
    check(openFree, "generate: no tile is blocked at rate 0");
  }
}

int main() {
  randomFollowsSplitMix64();
  blockRefusesOutsideBaseAndBlockedTiles();
  flowFieldOnAnOpenMapGoesDiagonally();
  flowFieldDoesNotCutCorners();
  flowFieldMarksEnclosedTilesUnreachable();
  spatialHashFindsPointsWithinRadius();
  spatialHashClampsOutsidePoints();
  spatialHashEmptyRebuild();
  percentileIsNearestRank();
  fnv1aMatchesTheReference();
  generateKeepsTheBaseFree();
  chunksNearClipsToTheMapAndKeepsRowOrder();
  chunksNearInsideTheMapHasTheWholeSquare();
  aChunkSurvivesEncodeAndDecode();
  opennessCountsTheUnblockedTilesWithinTheRadius();
  decodeChunkRefusesATruncatedPayload();
  theTerrainLayerIsTheSeedsMap();
  theCameraPathClosesAfterOneLap();
  aRegionEntryNamesItsFile();

  return failures == 0 ? 0 : 1;
}
