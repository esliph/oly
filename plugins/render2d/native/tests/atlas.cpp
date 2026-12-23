#include "oly/render2d/atlas.hpp"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <string_view>
#include <vector>

#include "atlas_file.hpp"
#include "oly/assets/memory_source.hpp"
#include "oly/assets/server.hpp"
#include "oly/assets/store.hpp"
#include "oly/ecs/world.hpp"

using oly::assets::Handle;
using oly::assets::LoadState;
using oly::render2d::Atlas;
using oly::render2d::AtlasRectangle;
using render2d_testing::Rgba;

namespace {

  constexpr Rgba Red{255, 0, 0, 255};

  struct Fixture {
    oly::ecs::World world;
    oly::assets::MemorySource source;
    oly::assets::AssetServer server;

    Fixture()
      : server(world, {.loaderThreads = 1, .deterministic = true}, [this] { return &source; }) {
      oly::render2d::registerAtlasLoader(server);
    }

    void step() {
      server.applyLeases({});
      server.update();
    }

    Handle<Atlas> loadReady(std::string_view path) {
      const Handle<Atlas> handle = server.load<Atlas>(path);

      while (server.state(handle.untyped) == LoadState::Loading) {
        step();
      }

      return handle;
    }

    const Atlas* get(Handle<Atlas> handle) {
      return world.resource<oly::assets::Assets<Atlas>>().get(handle);
    }
  };

}

TEST_CASE("an atlas file loads its rectangles and RGBA8 pixels") {
  Fixture fixture;
  const std::array<AtlasRectangle, 2> rectangles{{{0, 0, 2, 2}, {2, 0, 2, 2}}};

  fixture.source.write("a.atlas", render2d_testing::makeAtlasFile(rectangles, 4, 2, Red));

  const Handle<Atlas> handle = fixture.loadReady("a.atlas");
  const Atlas* atlas = fixture.get(handle);

  REQUIRE(atlas != nullptr);
  CHECK(atlas->width == 4);
  CHECK(atlas->height == 2);

  CHECK(atlas->rectangles == std::vector<AtlasRectangle>{{0, 0, 2, 2}, {2, 0, 2, 2}});

  CHECK(atlas->pixels.size() == 4 * 2 * 4);
  CHECK(atlas->pixels[0] == 255);
  CHECK(atlas->pixels[1] == 0);
}

TEST_CASE("a truncated atlas fails with its reason") {
  Fixture fixture;

  fixture.source.write("bad.atlas", {std::byte{0x45}, std::byte{0x4E}});

  const Handle<Atlas> handle = fixture.loadReady("bad.atlas");

  CHECK(fixture.server.state(handle.untyped) == LoadState::Failed);
  CHECK(fixture.server.error(handle.untyped) == "the atlas is truncated or malformed");
}

TEST_CASE("two loads of the same file take two different revisions") {
  Fixture fixture;
  const std::array<AtlasRectangle, 1> rectangles{{{0, 0, 2, 2}}};

  fixture.source.write("a.atlas", render2d_testing::makeAtlasFile(rectangles, 2, 2, Red));

  const Handle<Atlas> handle = fixture.loadReady("a.atlas");
  const uint64_t first = fixture.get(handle)->revision;

  fixture.source.write("a.atlas", render2d_testing::makeAtlasFile(rectangles, 2, 2, Red));
  fixture.server.pollNow();
  fixture.step();

  const uint64_t second = fixture.get(handle)->revision;

  CHECK(first != second);
}
