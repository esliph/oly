#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "asset_writer.hpp"
#include "assets.hpp"
#include "chunk_format.hpp"
#include "chunk_streaming.hpp"
#include "draw_snapshot.hpp"
#include "flow_field.hpp"
#include "frame_samples.hpp"
#include "hashing.hpp"
#include "oly/app/engine.hpp"
#include "oly/assets/file_source.hpp"
#include "oly/assets/server.hpp"
#include "oly/assets/store.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/render2d/atlas.hpp"
#include "oly/render2d/plugin.hpp"
#include "random.hpp"
#include "s7_streaming.hpp"
#include "schema.generated.hpp"
#include "spatial_hash.hpp"
#include "statistics.hpp"
#include "streaming.hpp"
#include "terrain_chunks.hpp"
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

  std::vector<std::byte> readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<char> characters{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    std::vector<std::byte> bytes(characters.size());

    std::transform(characters.begin(), characters.end(), bytes.begin(), [](char character) static { return static_cast<std::byte>(character); });

    return bytes;
  }

  void writeFile(const std::filesystem::path& path, std::span<const std::byte> bytes) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);

    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  }

  // Writing the 16 region files takes seconds, so the tests write them once and each fixture copies them.
  const std::filesystem::path& writtenAssets() {
    static const std::filesystem::path directory = [] {
      const std::filesystem::path written = std::filesystem::temp_directory_path() / ("enxame_unit_assets_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

      check(enxame::writeAssets(written, enxame::workloads::S7Seed), "writeAssets: the test assets are written");

      return written;
    }();

    return directory;
  }

  std::filesystem::path copyOfWrittenAssets() {
    const std::filesystem::path copy = writtenAssets().string() + "_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());

    std::filesystem::copy(writtenAssets(), copy);

    return copy;
  }

  class TemporaryDirectory {
   private:
    std::filesystem::path path_;

   public:
    explicit TemporaryDirectory(std::filesystem::path path)
      : path_(std::move(path)) {}
    TemporaryDirectory(const TemporaryDirectory&) = delete;
    TemporaryDirectory& operator=(const TemporaryDirectory&) = delete;

    ~TemporaryDirectory() {
      std::error_code ignored;

      std::filesystem::remove_all(path_, ignored);
    }

    const std::filesystem::path& path() const {
      return path_;
    }
  };

  // A copy of the written assets, read by a deterministic server with the Enxame's loaders that polls every millisecond.
  class EnxameAssetFixture {
   private:
    // Declared first, so the folder outlives the server's loader threads.
    TemporaryDirectory directory_;
    oly::ecs::World world_;
    oly::assets::FileSource source_;
    oly::assets::AssetServer server_;

   public:
    EnxameAssetFixture()
      : directory_(copyOfWrittenAssets()),
        source_(directory_.path()),
        server_(world_, {1, true, 1}, [this] { return &source_; }) {
      oly::render2d::registerAtlasLoader(server_);
      enxame::registerAssetLoaders(server_);
    }

    oly::assets::AssetServer& server() {
      return server_;
    }

    const std::filesystem::path& directory() const {
      return directory_.path();
    }

    template <class T>
    oly::assets::Handle<T> loadReady(std::string_view path) {
      const oly::assets::Handle<T> handle = server_.load<T>(path);

      server_.waitForLoads();

      return handle;
    }

    // The stamp moves a second ahead, so the poll sees the change on any file system's clock.
    void rewriteAtlasWithFirstSprite(enxame::SpriteRectangle sprite) {
      const std::filesystem::path path = directory_.path() / enxame::AtlasPath;
      std::optional<enxame::AtlasData> atlas = enxame::decodeAtlas(readFile(path));

      atlas->sprites[0] = sprite;

      const std::filesystem::file_time_type stamp = std::filesystem::last_write_time(path);

      writeFile(path, enxame::encodeAtlas(*atlas));
      std::filesystem::last_write_time(path, stamp + std::chrono::seconds(1));
    }

    // The steps until an update lists the event, `limit` when none does; each step waits 5 ms, so the poll can run.
    uint32_t stepUntilEvent(oly::assets::UntypedHandle handle, oly::assets::AssetEventKind kind, uint32_t limit) {
      for (uint32_t step = 0; step < limit; ++step) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        server_.update();

        for (const oly::assets::AssetEvent& event : server_.events()) {
          if (event.handle == handle && event.kind == kind) {
            return step;
          }
        }
      }

      return limit;
    }

    const oly::assets::Assets<oly::render2d::Atlas>& atlases() {
      return world_.resource<oly::assets::Assets<oly::render2d::Atlas>>();
    }

    const oly::assets::Assets<game::Chunk>& chunks() {
      return world_.resource<oly::assets::Assets<game::Chunk>>();
    }
  };

  // The entry of the region file, read with plain file calls.
  std::optional<enxame::ChunkData> decodeEntry(const std::filesystem::path& directory, enxame::ChunkCoordinate coordinate) {
    const std::vector<std::byte> region = readFile(directory / enxame::regionPath(coordinate));
    const uint32_t position = enxame::regionEntryPosition(enxame::regionEntry(coordinate));
    const std::optional<enxame::RegionEntry> entry = enxame::decodeRegionEntry(std::span(region).subspan(position, 8));

    return enxame::decodeChunk(std::span(region).subspan(entry->offset, entry->size));
  }

  void theAtlasReloadsWithoutARestart() {
    EnxameAssetFixture fixture;
    const oly::assets::Handle<oly::render2d::Atlas> atlas = fixture.loadReady<oly::render2d::Atlas>(enxame::AtlasPath);

    fixture.rewriteAtlasWithFirstSprite({8, 8, 16, 16});

    const uint32_t steps = fixture.stepUntilEvent(atlas.untyped, oly::assets::AssetEventKind::Modified, 200);

    check(steps < 200, "atlas: a changed atlas file reloads within 200 steps");
    check(fixture.atlases().get(atlas) != nullptr && fixture.atlases().get(atlas)->rectangles[0].x == 8, "atlas: the same handle reads the new first sprite");
  }

  void theAtlasHoldsRgbaPixels() {
    EnxameAssetFixture fixture;

    const oly::assets::Handle<oly::render2d::Atlas> handle = fixture.loadReady<oly::render2d::Atlas>(enxame::AtlasPath);

    const oly::render2d::Atlas* atlas = fixture.atlases().get(handle);

    check(atlas != nullptr && atlas->rectangles.size() == 4, "atlas: the four sprites of the written atlas load");
    check(atlas != nullptr && atlas->width == 32 && atlas->height == 32 && atlas->pixels.size() == 32u * 32u * 4u, "atlas: 32 x 32 pixels of four bytes");
    check(atlas != nullptr && atlas->pixels.size() > 3 && atlas->pixels[3] == 255, "atlas: an opaque bitmap converts with alpha 255");
  }

  void aChunkIsLoadedWithItsDependenciesOnlyOnceTheTilesetAndTheAtlasAre() {
    EnxameAssetFixture fixture;
    oly::assets::AssetServer& server = fixture.server();

    const oly::assets::Handle<game::Chunk> chunk = server.load<game::Chunk>(enxame::chunkPath({12, 5}));

    bool chunkLoadedBeforeItsDependencies = false;
    bool dependenciesLoaded = false;

    for (uint32_t step = 0; step < 10 && server.stateWithDependencies(chunk.untyped) != oly::assets::LoadState::Loaded; ++step) {
      server.update();
      chunkLoadedBeforeItsDependencies = chunkLoadedBeforeItsDependencies || (server.state(chunk.untyped) == oly::assets::LoadState::Loaded && server.stateWithDependencies(chunk.untyped) == oly::assets::LoadState::Loading);
    }

    if (server.stateWithDependencies(chunk.untyped) == oly::assets::LoadState::Loaded) {
      const oly::assets::Handle<game::Tileset> tileset = server.dependency<game::Tileset>(chunk, 0);
      const oly::assets::Handle<oly::render2d::Atlas> atlas = server.dependency<oly::render2d::Atlas>(tileset, 0);

      dependenciesLoaded = server.state(tileset.untyped) == oly::assets::LoadState::Loaded && server.state(atlas.untyped) == oly::assets::LoadState::Loaded;
    }

    check(chunkLoadedBeforeItsDependencies, "chunk: the chunk alone is Loaded while its dependencies still load");
    check(dependenciesLoaded, "chunk: stateWithDependencies is Loaded once the tileset and the atlas are");
  }

  void aChunkThroughTheServerEqualsDecodeChunk() {
    EnxameAssetFixture fixture;

    const enxame::ChunkCoordinate coordinate{37, 21};

    const oly::assets::Handle<game::Chunk> handle = fixture.loadReady<game::Chunk>(enxame::chunkPath(coordinate));

    const game::Chunk* chunk = fixture.chunks().get(handle);
    const std::optional<enxame::ChunkData> expected = decodeEntry(fixture.directory(), coordinate);

    check(chunk != nullptr && expected.has_value(), "chunk: the chunk and the region entry decode");
    check(chunk != nullptr && expected && chunk->layers == expected->layers && chunk->deposits == expected->deposits && chunk->openness == expected->openness, "chunk: the server's chunk is decodeChunk of the same entry");
  }

  void releasingEveryChunkLeaseFreesEveryChunkAtTheNextApplyPoint() {
    EnxameAssetFixture fixture;
    oly::assets::AssetServer& server = fixture.server();
    enxame::ChunkLeases leases;

    for (const enxame::ChunkCoordinate coordinate : enxame::chunksNear(0.0f, 0.0f, 1.0f, 1)) {
      leases.add(coordinate, server.load<game::Chunk>(enxame::chunkPath(coordinate)));
    }

    server.waitForLoads();

    const size_t loaded = enxame::liveChunkCount(server);

    leases.releaseAll(server);
    server.update();

    check(loaded == 4, "liveChunkCount: the four chunks of the corner are live");
    check(enxame::liveChunkCount(server) == 0, "releaseAll: no chunk is live after the next apply point");
    check(!leases.contains({0, 0}), "releaseAll: the leases forget every chunk");
  }

  void aChunkPathOutsideTheRegionFails() {
    EnxameAssetFixture fixture;

    const oly::assets::Handle<game::Chunk> handle = fixture.loadReady<game::Chunk>("r.0.0.region#256");

    check(fixture.server().state(handle.untyped) == oly::assets::LoadState::Failed, "chunk: an entry past the region's last fails");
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

  std::chrono::steady_clock::time_point atNanoseconds(uint64_t nanoseconds) {
    return std::chrono::steady_clock::time_point{std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::nanoseconds(nanoseconds))};
  }

  void aSampleWindowKeepsTheMostRecentValues() {
    enxame::SampleWindow window(3);

    for (const uint64_t value : {100u, 90u, 3u, 1u, 2u}) {
      window.add(value);
    }

    check(window.size() == 3 && window.percentileOrZero(100.0) == 3, "SampleWindow: a full window drops its oldest value");
  }

  void frameSamplesMeasureOneFrameInN() {
    enxame::FrameSamples samples(64, 8);
    std::vector<uint64_t> measured;

    for (uint64_t frame = 0; frame < 24; ++frame) {
      if (samples.measuresNextFrame()) {
        measured.push_back(frame);
      }

      samples.record(atNanoseconds(frame), 1, 0);
    }

    check(measured == std::vector<uint64_t>{7, 15, 23}, "FrameSamples: the last frame of each group of N takes the fence");
  }

  void frameSamplesCountAGpuTimeOnce() {
    enxame::FrameSamples samples(64, 8);

    for (uint64_t frame = 0; frame < 24; ++frame) {
      // As render2d publishes it: the time of frame 7 from frame 8 on, that of frame 15 from frame 16 on.
      uint64_t published = 0;

      if (frame >= 16) {
        published = 900;
      } else if (frame >= 8) {
        published = 500;
      }

      samples.record(atNanoseconds(frame), 1, published);
    }

    check(samples.gpus().size() == 2 && samples.gpus().percentileOrZero(50.0) == 500 && samples.gpus().percentileOrZero(100.0) == 900, "FrameSamples: a GPU time that persists is counted once");
  }

  void frameSamplesLeaveThePeriodsAfterAFenceOut() {
    enxame::FrameSamples samples(64, 8);
    uint64_t now = 0;

    for (uint64_t frame = 0; frame < 16; ++frame) {
      // The wait, the refill and the catch-up steps of the pipeline: the three periods after frame 7.
      const bool isPerturbed = frame >= 8 && frame <= 10;

      now += isPerturbed ? 9000 : 10;
      samples.record(atNanoseconds(now), 1, 0);
    }

    check(samples.periods().size() == 12 && samples.periods().percentileOrZero(100.0) == 10, "FrameSamples: the three periods after a measured frame are not sampled");
  }

  void frameSamplesCountEveryFramePastTheCapacity() {
    enxame::FrameSamples samples(4, 8);

    for (uint64_t frame = 0; frame < 40; ++frame) {
      samples.record(atNanoseconds(frame), frame, 0);
    }

    check(samples.frames() == 40 && samples.renders().size() == 4, "FrameSamples: frames is the total while the samples stay within the capacity");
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

  struct DrawnSprites {
    std::vector<enxame::Sprite> sprites;
  };

  void copyDrawnSprites(oly::app::Extracted<enxame::DrawSnapshot> snapshot, oly::app::FrameRes<DrawnSprites> drawn) {
    drawn->sprites = snapshot->sprites;
  }

  void theDrawSnapshotHoldsOneSpritePerDrawnEntity() {
    oly::ecs::World world;
    oly::app::Engine engine(world);

    enxame::addDrawExtraction(engine);

    DrawnSprites& drawn = engine.insertFrameResource(DrawnSprites{});

    engine.addSystem<&copyDrawnSprites>(oly::app::Render{}, "copyDrawnSprites");

    for (float index = 0.0f; index < 3.0f; ++index) {
      world.spawn(game::Enemy{}, oly::essentials2d::WorldTransform{index, 2.0f, 0.0f, 1.0f, 1.0f});
    }

    for (float index = 0.0f; index < 2.0f; ++index) {
      world.spawn(game::Turret{}, oly::essentials2d::WorldTransform{index, 5.0f, 0.0f, 1.0f, 1.0f});
    }

    engine.frame(0.0);
    engine.frame(1.0 / 60);

    check(drawn.sprites.size() == 5, "the draw snapshot holds one sprite per enemy and turret");
    check(drawn.sprites[0].size == 4.0f && drawn.sprites[0].color.red == 220 && drawn.sprites[0].color.green == 60 && drawn.sprites[0].color.blue == 60, "the first sprite is an enemy, 4 wide and red");
    check(drawn.sprites[3].size == 8.0f && drawn.sprites[3].x == 0.0f && drawn.sprites[3].y == 5.0f, "the turrets follow the enemies, 8 wide, at their transform");
  }

  struct ChangedChunks {
    uint32_t count = 0;
    enxame::TilePosition tile{0, 0};
    uint16_t value = 0;
  };

  void countChangedChunks(oly::app::Res<ChangedChunks> changed, oly::app::Query<const oly::essentials2d::Position, const oly::render2d::TileChunk, oly::ecs::Changed<oly::render2d::TileChunk>> chunks) {
    changed->count = 0;

    chunks.each([&](const oly::essentials2d::Position& position, const oly::render2d::TileChunk& chunk) {
      const float blockSize = static_cast<float>(oly::render2d::ChunkSide) * chunk.tileSize;
      const int32_t left = static_cast<int32_t>(position.x / blockSize) * static_cast<int32_t>(oly::render2d::ChunkSide);
      const int32_t top = static_cast<int32_t>(position.y / blockSize) * static_cast<int32_t>(oly::render2d::ChunkSide);
      const int32_t x = changed->tile.x - left;
      const int32_t y = changed->tile.y - top;

      ++changed->count;
      changed->value = chunk.tiles[static_cast<size_t>(y) * oly::render2d::ChunkSide + static_cast<size_t>(x)];
    });
  }

  struct TerrainFixture {
    oly::ecs::World world;
    oly::app::Engine engine{world};
    double time = 0.0;

    TerrainFixture() {
      engine.installPlugin<oly::essentials2d::Plugin>();

      uint64_t state = 5;

      world.insertResource(enxame::TileMap::generate(128, 128, 8.0f, 0.10f, state));
      world.insertResource(ChangedChunks{});

      enxame::createTerrainChunks(engine, {});
      engine.addSystem<&enxame::syncTerrainChunks>(oly::app::UpdateAfter{}, "syncTerrainChunks");
      engine.addSystem<&countChangedChunks>(oly::app::UpdateAfter{}, "countChangedChunks").after<&enxame::syncTerrainChunks>();
    }

    enxame::TileMap& map() {
      return world.resource<enxame::TileMap>();
    }

    enxame::TilePosition firstOpenTile() {
      enxame::TilePosition tile{40, 70};

      while (map().blocked(tile)) {
        ++tile.x;
      }

      return tile;
    }

    // One fixed step per call, after the frame that only records the time.
    void step() {
      if (time == 0.0) {
        engine.frame(time);
      }

      time += 1.0 / 60;
      engine.frame(time);
    }
  };

  void terrainChunksCoverTheMap() {
    TerrainFixture fixture;
    const enxame::TileMap& map = fixture.map();

    enxame::TilePosition blocked{0, 0};

    while (!map.blocked(blocked)) {
      ++blocked.x;
    }

    uint32_t chunks = 0;

    fixture.world.query<const oly::render2d::TileChunk>().each([&](const oly::render2d::TileChunk&) { ++chunks; });

    check(chunks == 16, "terrain chunks: a 128 x 128 map is 16 chunk entities");
    check(enxame::terrainTile(map, map.base()) == 1, "terrain chunks: the base tile is 1");
    check(enxame::terrainTile(map, blocked) == 2, "terrain chunks: a blocked tile is 2");
    check(enxame::terrainTile(map, fixture.firstOpenTile()) == oly::render2d::EmptyTile, "terrain chunks: an open tile is empty");
    check(enxame::terrainTile(map, {-1, 0}) == oly::render2d::EmptyTile, "terrain chunks: a tile outside the map is empty");
  }

  void placingATurretRewritesOnlyItsChunk() {
    TerrainFixture fixture;

    fixture.step();
    fixture.step();

    const enxame::TilePosition tile = fixture.firstOpenTile();

    fixture.world.resource<ChangedChunks>().tile = tile;

    fixture.map().block(tile);
    fixture.step();

    check(fixture.world.resource<ChangedChunks>().count == 1, "terrain chunks: blocking a tile changes exactly one chunk");
    check(fixture.world.resource<ChangedChunks>().value == 2, "terrain chunks: the changed chunk holds 2 at the blocked tile");
  }

  void anUnchangedMapWritesNoChunk() {
    TerrainFixture fixture;

    fixture.step();
    fixture.step();

    fixture.step();

    check(fixture.world.resource<ChangedChunks>().count == 0, "terrain chunks: an unchanged map changes no chunk");
  }

}

int main() {
  terrainChunksCoverTheMap();
  placingATurretRewritesOnlyItsChunk();
  anUnchangedMapWritesNoChunk();
  theDrawSnapshotHoldsOneSpritePerDrawnEntity();
  randomFollowsSplitMix64();
  blockRefusesOutsideBaseAndBlockedTiles();
  flowFieldOnAnOpenMapGoesDiagonally();
  flowFieldDoesNotCutCorners();
  flowFieldMarksEnclosedTilesUnreachable();
  spatialHashFindsPointsWithinRadius();
  spatialHashClampsOutsidePoints();
  spatialHashEmptyRebuild();
  percentileIsNearestRank();
  aSampleWindowKeepsTheMostRecentValues();
  frameSamplesMeasureOneFrameInN();
  frameSamplesCountAGpuTimeOnce();
  frameSamplesLeaveThePeriodsAfterAFenceOut();
  frameSamplesCountEveryFramePastTheCapacity();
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
  theAtlasHoldsRgbaPixels();
  aChunkIsLoadedWithItsDependenciesOnlyOnceTheTilesetAndTheAtlasAre();
  aChunkThroughTheServerEqualsDecodeChunk();
  aChunkPathOutsideTheRegionFails();
  releasingEveryChunkLeaseFreesEveryChunkAtTheNextApplyPoint();
  theAtlasReloadsWithoutARestart();

  std::error_code ignored;

  std::filesystem::remove_all(writtenAssets(), ignored);

  return failures == 0 ? 0 : 1;
}
