#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "atlas_file.hpp"
#include "draw_list.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/assets/memory_source.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/render2d/atlas.hpp"
#include "oly/render2d/plugin.hpp"

using oly::app::Engine;
using oly::assets::AssetSource;
using oly::assets::Handle;
using oly::assets::LoadState;
using oly::assets::MemorySource;
using oly::essentials2d::Position;
using oly::render2d::Atlas;
using oly::render2d::AtlasRectangle;
using oly::render2d::Sprite;
using oly::render2d::Statistics;

namespace {
  std::vector<std::byte> twoRectangles() {
    const std::array<AtlasRectangle, 2> rectangles{{{0, 0, 2, 2}, {2, 0, 2, 2}}};

    return render2d_testing::makeAtlasFile(rectangles, 4, 2, {255, 0, 0, 255});
  }

  struct ExtractedAtlases {
    size_t count = 0;
  };

  void countExtractedAtlases(oly::app::Extracted<oly::render2d::detail::DrawList> drawList, oly::app::FrameRes<ExtractedAtlases> extracted) {
    extracted->count = drawList->atlases.size();
  }

  struct Session {
    oly::ecs::World world;
    Engine engine{world, {.deterministicAssets = true}};
    Handle<Atlas> atlas;
    double time = 0.0;

    explicit Session(std::vector<std::byte> file) {
      std::unique_ptr<MemorySource> source = std::make_unique<MemorySource>();
      source->write("a.atlas", std::move(file));

      engine.provideService<AssetSource>("memory", std::move(source));
      engine.chooseService<AssetSource>("memory");
      engine.installPlugin<oly::essentials2d::Plugin>();
      engine.installPlugin<oly::render2d::Plugin>();
      oly::render2d::installWithoutDevice(engine);

      atlas = engine.assets().load<Atlas>("a.atlas");
    }

    Sprite sprite(uint16_t index) const {
      return Sprite{atlas, index, 2.0f, 2.0f, 255, 255, 255, 255, 0};
    }

    void frames(uint32_t count) {
      for (uint32_t frame = 0; frame < count; ++frame) {
        engine.frame(time);
        time += 1.0 / 60;
      }
    }

    uint32_t drawn() {
      return engine.frameResource<Statistics>().sprites;
    }
  };
}

TEST_CASE("a sprite is counted from the frame its atlas is loaded") {
  Session session(twoRectangles());
  session.world.spawn(Position{1.0f, 2.0f}, session.sprite(0));
  session.frames(1);
  const uint32_t before = session.drawn();

  session.frames(4);

  CHECK(before == 0);
  CHECK(session.drawn() == 1);
}

TEST_CASE("a sprite whose atlas failed to load is not drawn") {
  Session session({std::byte{0x45}, std::byte{0x4E}});
  session.world.spawn(Position{1.0f, 2.0f}, session.sprite(0));

  session.frames(5);

  REQUIRE(session.engine.assets().state(session.atlas.untyped) == LoadState::Failed);
  CHECK(session.drawn() == 0);
}

TEST_CASE("a sprite whose index is past its atlas's rectangles is not drawn") {
  Session session(twoRectangles());
  session.world.spawn(Position{1.0f, 2.0f}, session.sprite(1));
  session.world.spawn(Position{3.0f, 4.0f}, session.sprite(2));

  session.frames(5);

  CHECK(session.drawn() == 1);
}

TEST_CASE("a sprite with no WorldTransform is not drawn") {
  Session session(twoRectangles());
  session.world.spawn(session.sprite(0));

  session.frames(5);

  REQUIRE(session.engine.assets().state(session.atlas.untyped) == LoadState::Loaded);
  CHECK(session.drawn() == 0);
}

TEST_CASE("an atlas stays extracted while no sprite names it, so naming it again copies nothing") {
  Session session(twoRectangles());
  ExtractedAtlases& extracted = session.engine.insertFrameResource(ExtractedAtlases{});
  session.engine.addSystem<&countExtractedAtlases>(oly::app::Render{}, "countExtractedAtlases");
  const oly::ecs::Entity sprite = session.world.spawn(Position{1.0f, 2.0f}, session.sprite(0));
  session.frames(5);
  REQUIRE(extracted.count == 1);

  session.world.destroy(sprite);
  session.frames(4);

  CHECK(session.drawn() == 0);
  CHECK(extracted.count == 1);
}
