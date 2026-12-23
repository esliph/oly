#include "oly/render2d/triangles.hpp"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "atlas_file.hpp"
#include "draw_list.hpp"
#include "draw_order.hpp"
#include "machines.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/assets/memory_source.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/render2d/atlas.hpp"
#include "oly/render2d/plugin.hpp"

using oly::app::Engine;
using oly::app::Extract;
using oly::app::Extracted;
using oly::app::ExtractInto;
using oly::app::FrameRes;
using oly::app::Render;
using oly::assets::AssetSource;
using oly::assets::Handle;
using oly::assets::MemorySource;
using oly::render2d::Atlas;
using oly::render2d::AtlasRectangle;
using oly::render2d::Statistics;
using oly::render2d::TriangleList;
using oly::render2d::detail::DrawList;
using oly::render2d::detail::DrawOrder;

namespace {

  struct Named {
    Handle<Atlas> atlas;
  };

  struct Seen {
    size_t vertices = 0;
    size_t indices = 0;
    size_t batches = 0;
    size_t atlases = 0;
  };

  struct Starts {
    std::vector<size_t> sizes;
    std::vector<size_t> capacities;
  };

  void addQuad(TriangleList& triangles, int16_t layer, Handle<Atlas> atlas = {}) {
    const uint32_t firstVertex = static_cast<uint32_t>(triangles.vertices.size());
    const uint32_t firstIndex = static_cast<uint32_t>(triangles.indices.size());

    triangles.vertices.resize(firstVertex + 4);

    for (const uint32_t corner : {0u, 1u, 2u, 0u, 2u, 3u}) {
      triangles.indices.push_back(firstVertex + corner);
    }

    triangles.batches.push_back({atlas, firstIndex, 6, layer, oly::render2d::Blend::Alpha, oly::render2d::Sampling::Nearest, oly::render2d::Space::World});
  }

  void extractQuad(ExtractInto<TriangleList> triangles) {
    addQuad(*triangles, 0);
  }

  void extractNamedQuad(FrameRes<const Named> named, ExtractInto<TriangleList> triangles) {
    addQuad(*triangles, 0, named->atlas);
  }

  void extractMeasuredQuad(ExtractInto<TriangleList> triangles, FrameRes<Starts> starts) {
    starts->sizes.push_back(triangles->vertices.size() + triangles->indices.size() + triangles->batches.size());
    starts->capacities.push_back(triangles->vertices.capacity());

    addQuad(*triangles, 0);
  }

  void recordList(Extracted<TriangleList> triangles, FrameRes<Seen> seen) {
    seen->vertices = triangles->vertices.size();
    seen->indices = triangles->indices.size();
    seen->batches = triangles->batches.size();
  }

  void recordAtlases(Extracted<DrawList> drawList, FrameRes<Seen> seen) {
    seen->atlases = drawList->atlases.size();
  }

  struct Session {
    oly::ecs::World world;
    Engine engine{world, {.deterministicAssets = true}};
    Seen& seen = engine.insertFrameResource(Seen{});
    double time = 0.0;

    Session() {
      engine.installPlugin<oly::essentials2d::Plugin>();
    }

    void frames(uint32_t count) {
      for (uint32_t frame = 0; frame < count; ++frame) {
        engine.frame(time);
        time += 1.0 / 60;
      }
    }
  };

  struct HeadlessSession : Session {
    HeadlessSession() {
      engine.installPlugin<oly::render2d::Plugin>();
    }
  };

  struct AtlasSession : HeadlessSession {
    Named& named = engine.insertFrameResource(Named{});

    AtlasSession() {
      const std::array<AtlasRectangle, 1> rectangles{{{0, 0, 2, 2}}};
      std::unique_ptr<MemorySource> source = std::make_unique<MemorySource>();
      source->write("a.atlas", render2d_testing::makeAtlasFile(rectangles, 2, 2, {255, 0, 0, 255}));

      engine.provideService<AssetSource>("memory", std::move(source));
      engine.chooseService<AssetSource>("memory");
      oly::render2d::installWithoutDevice(engine);
      engine.addSystem<&extractNamedQuad>(Extract{}, "extractNamedQuad");
      engine.addSystem<&recordAtlases>(Render{}, "recordAtlases");
    }
  };

}

TEST_CASE("a headless game fills the list and its frames run") {
  HeadlessSession session;

  session.engine.addSystem<&extractQuad>(Extract{}, "extractQuad");
  session.engine.addSystem<&recordList>(Render{}, "recordList");

  session.frames(3);

  CHECK(session.seen.vertices == 4);
  CHECK(session.seen.indices == 6);
  CHECK(session.seen.batches == 1);
}

TEST_CASE("installWithoutDevice after Plugin does not add the triangles twice") {
  HeadlessSession session;

  oly::render2d::installWithoutDevice(session.engine);
  session.engine.addSystem<&extractQuad>(Extract{}, "extractQuad");

  session.frames(2);

  CHECK(session.engine.frameResource<Statistics>().triangleBatches == 1);
}

TEST_CASE("Plugin after installWithoutDevice does not add the triangles twice") {
  Session session;

  oly::render2d::registerAtlasLoader(session.engine.assets());
  oly::render2d::installWithoutDevice(session.engine);
  session.engine.installPlugin<oly::render2d::Plugin>();
  session.engine.addSystem<&extractQuad>(Extract{}, "extractQuad");

  session.frames(2);

  CHECK(session.engine.frameResource<Statistics>().triangleBatches == 1);
}

TEST_CASE("the list is empty when the game's system starts, and keeps its capacity") {
  HeadlessSession session;
  Starts& starts = session.engine.insertFrameResource(Starts{});

  session.engine.addSystem<&extractMeasuredQuad>(Extract{}, "extractMeasuredQuad");

  session.frames(4);

  CHECK(starts.sizes == std::vector<size_t>{0, 0, 0, 0});

  CHECK(starts.capacities[2] >= 4);
  CHECK(starts.capacities[3] >= 4);
}

TEST_CASE("shapes leave when their system stops") {
  HeadlessSession session;

  oly::render2d::installWithoutDevice(session.engine);
  session.engine.declareMachine(machines::game);
  session.engine.addSystem<&extractQuad>(Extract{}, "extractQuad").inStates({machines::menu});

  const Statistics& statistics = session.engine.frameResource<Statistics>();

  session.frames(3);

  CHECK(statistics.triangleBatches == 1);

  session.engine.requestState(machines::playing);
  session.frames(1);

  CHECK(statistics.triangleBatches == 0);

  session.frames(1);

  CHECK(statistics.triangleBatches == 0);
}

TEST_CASE("an atlas named only by a batch is extracted") {
  AtlasSession session;

  session.named.atlas = session.engine.assets().load<Atlas>("a.atlas");

  session.frames(3);

  CHECK(session.seen.atlases == 1);
}

TEST_CASE("a solid batch and an atlas not loaded add no atlas") {
  AtlasSession session;

  session.frames(2);

  CHECK(session.seen.atlases == 0);

  session.named.atlas = session.engine.assets().load<Atlas>("missing.atlas");
  session.frames(2);

  CHECK(session.seen.atlases == 0);
}

TEST_CASE("batches are ordered by layer, then by position") {
  TriangleList triangles;

  for (const int16_t layer : {2, 0, 2, -1}) {
    addQuad(triangles, layer);
  }

  DrawOrder order;

  oly::render2d::detail::orderBatches(triangles, order);

  CHECK(order.indices == std::vector<uint32_t>{3, 1, 0, 2});
}

TEST_CASE("the statistics count the vertices and batches") {
  HeadlessSession session;

  oly::render2d::installWithoutDevice(session.engine);
  session.engine.addSystem<&extractQuad>(Extract{}, "extractQuad");

  session.frames(2);

  CHECK(session.engine.frameResource<Statistics>().triangleVertices == 4);
  CHECK(session.engine.frameResource<Statistics>().triangleBatches == 1);
}
