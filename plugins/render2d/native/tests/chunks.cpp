#include <doctest/doctest.h>

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/render2d/atlas.hpp"
#include "oly/render2d/plugin.hpp"

using oly::app::Commands;
using oly::app::Engine;
using oly::app::EngineConfig;
using oly::app::Extracted;
using oly::app::FrameRes;
using oly::app::Lookup;
using oly::app::Res;
using oly::ecs::Entity;
using oly::ecs::World;
using oly::essentials2d::Position;
using oly::render2d::Statistics;
using oly::render2d::TileChunk;

namespace {

  constexpr uint32_t ChunkCount = 3;

  using Step = std::function<void(Commands&, Lookup<TileChunk>&)>;

  // What the next fixed step does, once, in each of its two phases.
  struct Script {
    Step before;
    Step update;
  };

  struct Totals {
    uint32_t uploaded = 0;
    uint64_t bytes = 0;
    uint32_t freed = 0;
    uint32_t framesWithUploads = 0;
    uint32_t firstNonZeroUploads = 0;
  };

  void runBefore(Res<Script> script, Commands commands, Lookup<TileChunk> chunks) {
    if (Step step = std::exchange(script->before, nullptr)) {
      step(commands, chunks);
    }
  }

  void runUpdate(Res<Script> script, Commands commands, Lookup<TileChunk> chunks) {
    if (Step step = std::exchange(script->update, nullptr)) {
      step(commands, chunks);
    }
  }

  void count(FrameRes<const Statistics> statistics, FrameRes<Totals> totals) {
    totals->uploaded += statistics->chunksUploaded;
    totals->bytes += statistics->bytesUploaded;
    totals->freed += statistics->chunksFreed;

    if (statistics->chunksUploaded == 0) {
      return;
    }

    if (totals->framesWithUploads == 0) {
      totals->firstNonZeroUploads = statistics->chunksUploaded;
    }

    ++totals->framesWithUploads;
  }

  struct Session {
    World world;
    Engine engine;
    std::vector<Entity> chunks;
    double time = 0.0;

    explicit Session(EngineConfig config)
      : engine(world, config) {
      engine.installPlugin<oly::essentials2d::Plugin>();
      oly::render2d::registerAtlasLoader(engine.assets());
      oly::render2d::installWithoutDevice(engine);

      world.insertResource(Script{});
      engine.insertFrameResource(Totals{});
      engine.addSystem<&runBefore>(oly::app::UpdateBefore{}, "runBefore");
      engine.addSystem<&runUpdate>(oly::app::Update{}, "runUpdate");
      engine.addSystem<&count>(oly::app::Render{}, "count").after("render2d.planChunks");

      for (uint32_t index = 0; index < ChunkCount; ++index) {
        TileChunk chunk{};
        chunk.tiles.fill(static_cast<uint16_t>(index));
        chunks.push_back(world.spawn(Position{static_cast<float>(index), 0.0f}, chunk));
      }
    }

    void frames(uint32_t count) {
      for (uint32_t frame = 0; frame < count; ++frame) {
        engine.frame(time);
        time += 1.0 / 60;
      }

      engine.waitForSimulation();
    }

    // Runs long enough for both instances of the snapshot to hold the chunks, then forgets what that cost.
    void settle() {
      frames(6);
      totals() = Totals{};
    }

    Totals& totals() {
      return engine.frameResource<Totals>();
    }

    Script& script() {
      return world.resource<Script>();
    }

    Statistics& statistics() {
      return engine.frameResource<Statistics>();
    }
  };

  EngineConfig sequential() {
    return EngineConfig{.pipelined = false};
  }

  EngineConfig pipelined() {
    return EngineConfig{.threadCount = 2, .pipelined = true};
  }

}

TEST_CASE("N chunks upload once, then nothing while they do not change") {
  EngineConfig config;

  SUBCASE("sequential") {
    config = sequential();
  }

  SUBCASE("pipelined") {
    config = pipelined();
  }

  Session session(config);

  session.frames(12);

  CHECK(session.totals().firstNonZeroUploads == 3);
  CHECK(session.totals().uploaded == 3);
  CHECK(session.totals().bytes == 3 * 2048);
}

TEST_CASE("changing one tile of one chunk uploads that chunk exactly once") {
  EngineConfig config;

  SUBCASE("sequential") {
    config = sequential();
  }

  SUBCASE("pipelined") {
    config = pipelined();
  }

  Session session(config);

  session.settle();
  session.script().update = [entity = session.chunks[1]](Commands&, Lookup<TileChunk>& chunks) { chunks.get(entity).tiles[5] = 99; };

  session.frames(10);

  CHECK(session.totals().uploaded == 1);
  CHECK(session.totals().framesWithUploads == 1);
}

TEST_CASE("a write that leaves the tiles as they were uploads nothing") {
  EngineConfig config;

  SUBCASE("sequential") {
    config = sequential();
  }

  SUBCASE("pipelined") {
    config = pipelined();
  }

  Session session(config);

  session.settle();
  session.script().update = [entity = session.chunks[1]](Commands&, Lookup<TileChunk>& chunks) { chunks.get(entity).tiles[5] = 1; };

  session.frames(10);

  CHECK(session.totals().uploaded == 0);
}

TEST_CASE("a destroyed chunk entity is freed") {
  EngineConfig config;

  SUBCASE("sequential") {
    config = sequential();
  }

  SUBCASE("pipelined") {
    config = pipelined();
  }

  Session session(config);

  session.settle();
  session.script().update = [entity = session.chunks[1]](Commands& commands, Lookup<TileChunk>&) { commands.destroy(entity); };

  session.frames(10);

  CHECK(session.totals().freed == 1);
  CHECK(session.statistics().residentChunks == 2);
}

TEST_CASE("a chunk entity that loses its TileChunk is freed") {
  EngineConfig config;

  SUBCASE("sequential") {
    config = sequential();
  }

  SUBCASE("pipelined") {
    config = pipelined();
  }

  Session session(config);

  session.settle();
  session.script().update = [entity = session.chunks[1]](Commands& commands, Lookup<TileChunk>&) { commands.remove<TileChunk>(entity); };

  session.frames(10);

  CHECK(session.totals().freed == 1);
  CHECK(session.statistics().residentChunks == 2);
}

TEST_CASE("a chunk destroyed and another spawned in the same step free one and upload one") {
  EngineConfig config;

  SUBCASE("sequential") {
    config = sequential();
  }

  SUBCASE("pipelined") {
    config = pipelined();
  }

  Session session(config);

  session.settle();

  const Entity old = session.chunks[1];
  Entity fresh{};

  session.script().before = [old](Commands& commands, Lookup<TileChunk>&) { commands.destroy(old); };

  session.script().update = [&fresh](Commands& commands, Lookup<TileChunk>&) {
    TileChunk chunk{};
    chunk.tiles.fill(1);

    fresh = commands.spawn(Position{1.0f, 0.0f}, chunk);
  };

  session.frames(10);

  REQUIRE(fresh.index == old.index);

  CHECK(session.totals().freed == 1);
  CHECK(session.totals().uploaded == 1);
  CHECK(session.statistics().residentChunks == 3);
}
