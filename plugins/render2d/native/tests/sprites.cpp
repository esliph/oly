#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

#include "atlas_file.hpp"
#include "components.hpp"
#include "draw_list.hpp"
#include "draw_order.hpp"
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
using oly::ecs::Entity;
using oly::essentials2d::Position;
using oly::essentials2d::WorldTransform;
using oly::render2d::Atlas;
using oly::render2d::AtlasRectangle;
using oly::render2d::Sprite;
using oly::render2d::Statistics;
using oly::render2d::TileChunk;
using oly::render2d::detail::depthOrder;
using oly::render2d::detail::DrawList;
using oly::render2d::detail::DrawOrder;

namespace {

  std::vector<std::byte> twoRectangles() {
    const std::array<AtlasRectangle, 2> rectangles{{{0, 0, 2, 2}, {2, 0, 2, 2}}};
    return render2d_testing::makeAtlasFile(rectangles, 4, 2, {255, 0, 0, 255});
  }

  struct ExtractedAtlases {
    size_t count = 0;
  };

  void countExtractedAtlases(oly::app::Extracted<DrawList> drawList, oly::app::FrameRes<ExtractedAtlases> extracted) {
    extracted->count = drawList->atlases.size();
  }

  // The indices live from frame to frame, as the renderer keeps them.
  struct RecordedOrder {
    DrawOrder spriteOrder;
    DrawOrder chunkOrder;
    std::vector<Entity> sprites;
    std::vector<Entity> chunks;
  };

  void recordDrawOrder(oly::app::Extracted<DrawList> drawList, oly::app::FrameRes<RecordedOrder> drawn) {
    oly::render2d::detail::orderSprites(*drawList, drawn->spriteOrder);
    oly::render2d::detail::orderChunks(*drawList, drawn->chunkOrder);

    drawn->sprites.clear();
    drawn->chunks.clear();

    for (const uint32_t index : drawn->spriteOrder.indices) {
      drawn->sprites.push_back(drawList->spriteKeys[index].entity);
    }

    for (const uint32_t index : drawn->chunkOrder.indices) {
      drawn->chunks.push_back(drawList->chunks[index].entity);
    }
  }

  struct Session {
    oly::ecs::World world;
    Engine engine{world, {.deterministicAssets = true}};
    Handle<Atlas> atlas;
    double time = 0.0;

    explicit Session(std::vector<std::byte> file) {
      std::unique_ptr<MemorySource> source = std::make_unique<MemorySource>();
      source->write("a.atlas", file);
      source->write("b.atlas", std::move(file));

      engine.provideService<AssetSource>("memory", std::move(source));
      engine.chooseService<AssetSource>("memory");
      engine.installPlugin<oly::essentials2d::Plugin>();
      engine.installPlugin<oly::render2d::Plugin>();
      oly::render2d::installWithoutDevice(engine);

      atlas = engine.assets().load<Atlas>("a.atlas");
    }

    Sprite sprite(uint16_t index) const {
      return Sprite{atlas, index, 2.0f, 2.0f, 255, 255, 255, 255, 0, 0.0f};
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

  void sortByY(oly::app::Query<Sprite, const WorldTransform> sprites) {
    sprites.each([](Sprite& sprite, const WorldTransform& transform) { sprite.depth = transform.y; });
  }

  struct OrderSession : Session {
    Handle<Atlas> otherAtlas;
    RecordedOrder& recorded;

    OrderSession()
      : Session(twoRectangles()),
        otherAtlas(engine.assets().load<Atlas>("b.atlas")),
        recorded(engine.insertFrameResource(RecordedOrder{})) {
      engine.addSystem<&recordDrawOrder>(oly::app::Render{}, "recordDrawOrder");
    }

    Entity spawnSprite(Handle<Atlas> from, float depth, int16_t layer = 0) {
      Sprite spawned = sprite(0);
      spawned.atlas = from;
      spawned.layer = layer;
      spawned.depth = depth;

      return world.spawn(Position{0.0f, 0.0f}, spawned);
    }

    Entity spawnChunk(int16_t layer) {
      return world.spawn(Position{0.0f, 0.0f}, TileChunk{atlas, 1.0f, {}, layer});
    }

    void destroy(Entity entity) {
      world.destroy(entity);

      CHECK_INVARIANTS(world);
    }

    std::vector<Entity> sortedByDepthThenIndex(std::vector<Entity> sprites) {
      std::ranges::sort(sprites, {}, [&](Entity entity) { return std::tuple(world.get<const Sprite>(entity).depth, entity.index); });

      return sprites;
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

TEST_CASE("within a layer a lower depth is drawn first, across two atlases") {
  OrderSession session;

  const Entity top = session.spawnSprite(session.atlas, 2.5f);
  const Entity bottom = session.spawnSprite(session.atlas, -1.0f);
  const Entity middle = session.spawnSprite(session.otherAtlas, 1.0f);
  const Entity lowerLayer = session.spawnSprite(session.otherAtlas, 9.0f, -1);

  session.frames(5);

  CHECK(session.recorded.sprites == std::vector{lowerLayer, bottom, middle, top});
}

TEST_CASE("sprites of one depth are ordered by atlas, then by entity") {
  OrderSession session;

  REQUIRE(session.atlas.untyped.slot < session.otherAtlas.untyped.slot);

  const Entity unrelated = session.spawnSprite(session.atlas, 0.0f, 1);
  const Entity otherFirst = session.spawnSprite(session.otherAtlas, 0.0f);
  const Entity first = session.spawnSprite(session.atlas, 0.0f);
  const Entity otherSecond = session.spawnSprite(session.otherAtlas, 0.0f);
  const Entity second = session.spawnSprite(session.atlas, 0.0f);

  session.destroy(unrelated);

  session.frames(5);

  CHECK(session.recorded.sprites == std::vector{first, second, otherFirst, otherSecond});
}

TEST_CASE("destroying an unrelated entity of the same table keeps the draw order") {
  OrderSession session;

  const Entity unrelated = session.world.spawn(Position{0.0f, 0.0f}, session.sprite(9));
  const Entity first = session.spawnSprite(session.atlas, 0.0f);
  const Entity second = session.spawnSprite(session.atlas, 0.0f);
  const Entity third = session.spawnSprite(session.atlas, 0.0f);

  session.frames(5);

  const std::vector<Entity> before = session.recorded.sprites;

  session.destroy(unrelated);
  session.frames(1);

  CHECK(before == std::vector{first, second, third});
  CHECK(session.recorded.sprites == before);
}

TEST_CASE("the draw order follows depths that change and sprites that come and go") {
  OrderSession session;

  const Entity first = session.spawnSprite(session.atlas, 1.0f);
  const Entity second = session.spawnSprite(session.atlas, 2.0f);
  const Entity third = session.spawnSprite(session.atlas, 3.0f);

  session.frames(5);

  REQUIRE(session.recorded.sprites == std::vector{first, second, third});

  session.world.get<Sprite>(first).depth = 4.0f;
  session.frames(1);

  const std::vector<Entity> moved = session.recorded.sprites;

  session.destroy(second);
  session.frames(1);

  const std::vector<Entity> removed = session.recorded.sprites;

  const Entity fourth = session.spawnSprite(session.atlas, 0.0f);
  const Entity fifth = session.spawnSprite(session.atlas, 3.5f);

  session.frames(1);

  CHECK(moved == std::vector{second, third, first});
  CHECK(removed == std::vector{third, first});
  CHECK(session.recorded.sprites == std::vector{fourth, third, fifth, first});
}

TEST_CASE("a system that writes y as the depth after the propagation sorts the sprites top-down") {
  OrderSession session;

  session.engine.addSystem<&sortByY>(oly::app::UpdateAfter{}, "sortByY");

  const Entity front = session.spawnSprite(session.atlas, 0.0f);
  const Entity back = session.spawnSprite(session.atlas, 0.0f);

  session.world.get<Position>(front).y = 20.0f;
  session.world.get<Position>(back).y = 10.0f;

  session.frames(5);

  const std::vector<Entity> before = session.recorded.sprites;

  session.world.get<Position>(front).y = 5.0f;
  session.frames(2);

  CHECK(before == std::vector{back, front});
  CHECK(session.recorded.sprites == std::vector{front, back});
}

TEST_CASE("the draw order is the sorted one on every frame while many sprites move, die and appear") {
  constexpr uint32_t Frames = 12;
  constexpr uint32_t ChangesPerFrame = 40;

  OrderSession session;
  std::vector<Entity> sprites;

  for (uint32_t index = 0; index < 500; ++index) {
    sprites.push_back(session.spawnSprite(session.atlas, static_cast<float>(index * 37 % 101)));
  }

  session.frames(5);

  for (uint32_t frame = 0; frame < Frames; ++frame) {
    CAPTURE(frame);

    for (uint32_t change = 0; change < ChangesPerFrame; ++change) {
      const size_t moved = (frame * 211 + change * 17) % sprites.size();

      session.world.get<Sprite>(sprites[moved]).depth = static_cast<float>((frame * 53 + change * 29) % 101);

      const size_t destroyed = (frame * 97 + change * 13) % sprites.size();

      session.destroy(sprites[destroyed]);
      sprites.erase(sprites.begin() + static_cast<std::ptrdiff_t>(destroyed));
    }

    // Fewer sprites on the even frames and more on the odd ones.
    for (uint32_t spawned = 0; spawned < frame % 2 * 2 * ChangesPerFrame; ++spawned) {
      sprites.push_back(session.spawnSprite(session.atlas, static_cast<float>(spawned * 41 % 101)));
    }

    session.frames(1);

    CHECK(session.recorded.sprites == session.sortedByDepthThenIndex(sprites));
  }
}

TEST_CASE("a NaN depth is drawn last in its layer and -0.0 is the depth 0.0") {
  constexpr float NotANumber = std::numeric_limits<float>::quiet_NaN();
  constexpr float Infinity = std::numeric_limits<float>::infinity();

  OrderSession session;

  const Entity notANumber = session.spawnSprite(session.atlas, NotANumber);
  const Entity negativeNotANumber = session.spawnSprite(session.atlas, -NotANumber);
  const Entity infinite = session.spawnSprite(session.atlas, Infinity);
  const Entity zero = session.spawnSprite(session.atlas, 0.0f);
  const Entity negativeZero = session.spawnSprite(session.atlas, -0.0f);
  const Entity otherZero = session.spawnSprite(session.atlas, 0.0f);
  const Entity negativeInfinite = session.spawnSprite(session.atlas, -Infinity);
  const Entity upperLayer = session.spawnSprite(session.atlas, 0.0f, 1);

  session.frames(5);

  CHECK(session.recorded.sprites == std::vector{negativeInfinite, zero, negativeZero, otherZero, infinite, notANumber, negativeNotANumber, upperLayer});
}

TEST_CASE("depthOrder ascends with the depth over the whole range of a float") {
  using Limits = std::numeric_limits<float>;
  const std::array ascending{-Limits::infinity(), Limits::lowest(), -1.5f, -1.0f, -Limits::min(), -Limits::denorm_min(), 0.0f, Limits::denorm_min(), Limits::min(), 1.0f, 1.5f, Limits::max(), Limits::infinity(), Limits::quiet_NaN()};

  for (size_t index = 1; index < ascending.size(); ++index) {
    CAPTURE(ascending[index]);

    CHECK(depthOrder(ascending[index - 1]) < depthOrder(ascending[index]));
  }

  CHECK(depthOrder(-0.0f) == depthOrder(0.0f));
  CHECK(depthOrder(-Limits::quiet_NaN()) == depthOrder(Limits::quiet_NaN()));
}

TEST_CASE("destroying a tile chunk keeps the draw order of the others") {
  OrderSession session;

  const Entity unrelated = session.spawnChunk(0);
  const Entity first = session.spawnChunk(0);
  const Entity lowerLayer = session.spawnChunk(-1);
  const Entity second = session.spawnChunk(0);
  const Entity third = session.spawnChunk(0);

  session.frames(5);

  const std::vector<Entity> before = session.recorded.chunks;

  session.destroy(unrelated);
  session.frames(1);

  CHECK(before == std::vector{lowerLayer, unrelated, first, second, third});
  CHECK(session.recorded.chunks == std::vector{lowerLayer, first, second, third});
}
