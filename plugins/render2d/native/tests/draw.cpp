#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "atlas_file.hpp"
#include "oly/app/engine.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/native_host/window.hpp"
#include "oly/render2d/atlas.hpp"
#include "oly/render2d/plugin.hpp"
#include "target_capture.hpp"

using oly::app::Engine;
using oly::assets::Handle;
using oly::essentials2d::Position;
using oly::native_host::installWindow;
using oly::native_host::Window;
using oly::render2d::Atlas;
using oly::render2d::AtlasRectangle;
using oly::render2d::EmptyTile;
using oly::render2d::Sprite;
using oly::render2d::TileChunk;
using oly::render2d::View;
using oly::render2d::ViewCenter;
using render2d_testing::Rgba;

namespace {

  constexpr Rgba Black{0, 0, 0, 255};
  constexpr Rgba Red{255, 0, 0, 255};
  constexpr Rgba Blue{0, 0, 255, 255};
  constexpr Rgba Green{0, 255, 0, 255};

  // The logical area of the window below starts here, in window pixels, at scale 1.
  constexpr uint32_t LogicalLeft = 80;

  class AssetFolder {
   private:
    std::filesystem::path path_;

   public:
    AssetFolder()
      : path_(std::filesystem::temp_directory_path() / "oly-render2d-draw") {
      std::filesystem::remove_all(path_);
      std::filesystem::create_directories(path_);
    }

    ~AssetFolder() {
      std::filesystem::remove_all(path_);
    }

    AssetFolder(const AssetFolder&) = delete;
    AssetFolder& operator=(const AssetFolder&) = delete;

    std::string root() const {
      return path_.string();
    }

    void writeAtlas(const char* name, Rgba fill, uint32_t width = 2) const {
      const std::filesystem::path file = path_ / name;
      const bool existed = std::filesystem::exists(file);
      const std::filesystem::file_time_type previous = existed ? std::filesystem::last_write_time(file) : std::filesystem::file_time_type{};
      const std::array<AtlasRectangle, 1> rectangles{{{0, 0, 2, 2}}};
      const std::vector<std::byte> bytes = render2d_testing::makeAtlasFile(rectangles, width, 2, fill);

      std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));

      if (existed) {
        std::filesystem::last_write_time(file, previous + std::chrono::seconds(2));
      }
    }
  };

  struct Session {
    AssetFolder folder;
    oly::ecs::World world;
    Engine engine;
    Handle<Atlas> red;
    Handle<Atlas> green;
    double time = 0.0;

    explicit Session(bool pipelined = false)
      : engine(world, {.deterministicAssets = true, .assetRoot = folder.root(), .pipelined = pipelined}) {
      folder.writeAtlas("red.atlas", Red);
      folder.writeAtlas("green.atlas", Green);

      installWindow(engine, Window({"draw", 320, 200})).setLogicalSize({160, 200});
      engine.installPlugin<oly::essentials2d::Plugin>();
      engine.installPlugin<oly::render2d::Plugin>();
      render2d_testing::addTargetCapture<oly::app::Render>(engine);

      red = engine.assets().load<Atlas>("red.atlas");
      green = engine.assets().load<Atlas>("green.atlas");
    }

    void spawnSprite(Handle<Atlas> atlas, int16_t layer, float depth = 0.0f) {
      world.spawn(Position{40.0f, 50.0f}, Sprite{atlas, 0, 10.0f, 10.0f, 255, 255, 255, 255, layer, depth});
    }

    oly::ecs::Entity spawnChunk(uint16_t firstTile) {
      TileChunk chunk{red, 4.0f, {}, 0};
      chunk.tiles.fill(EmptyTile);
      chunk.tiles[0] = firstTile;

      return world.spawn(Position{0.0f, 0.0f}, chunk);
    }

    void setFirstTile(oly::ecs::Entity chunk, uint16_t tile) {
      engine.world().get<TileChunk>(chunk).tiles[0] = tile;
    }

    void frames(uint32_t count) {
      for (uint32_t frame = 0; frame < count; ++frame) {
        engine.frame(time);
        time += 1.0 / 60;
      }
    }

    Rgba pixel(uint32_t x, uint32_t y) {
      return render2d_testing::capturedPixel(engine, x, y);
    }
  };

}

TEST_CASE("a sprite is drawn at its WorldTransform in the letterboxed logical area") {
  Session session;

  session.spawnSprite(session.red, 0);

  session.frames(3);

  CHECK(session.pixel(LogicalLeft + 40, 50) == Red);
  CHECK(session.pixel(10, 100) == Black);
  CHECK(session.pixel(LogicalLeft + 100, 150) == Black);
}

TEST_CASE("a tile chunk draws its tiles and an empty tile draws nothing") {
  Session session;

  session.spawnChunk(0);

  session.frames(3);

  CHECK(session.pixel(LogicalLeft + 2, 2) == Red);
  CHECK(session.pixel(LogicalLeft + 6, 2) == Black);
}

TEST_CASE("a tile index past the atlas's rectangles draws nothing") {
  Session session;

  session.spawnChunk(7);

  session.frames(3);

  CHECK(session.pixel(LogicalLeft + 2, 2) == Black);
}

TEST_CASE("the view's center and zoom move the picture") {
  Session session;

  session.spawnSprite(session.red, 0);
  session.engine.frameResource<View>() = View{2.0f, ViewCenter{40.0f, 50.0f}};

  session.frames(3);

  CHECK(session.pixel(160, 100) == Red);
}

TEST_CASE("a higher layer draws over a lower one whatever the spawn order") {
  Session session;

  session.spawnSprite(session.green, 1);
  session.spawnSprite(session.red, 0);

  session.frames(3);

  CHECK(session.pixel(LogicalLeft + 40, 50) == Green);
}

TEST_CASE("a higher depth draws over a lower one of another atlas in the same layer") {
  Session session;

  session.spawnSprite(session.red, 0, 2.0f);
  session.spawnSprite(session.green, 0, 1.0f);

  session.frames(3);

  CHECK(session.pixel(LogicalLeft + 40, 50) == Red);
}

TEST_CASE("changing the atlas file redraws with its new pixels") {
  Session session;

  session.spawnSprite(session.red, 0);
  session.frames(3);

  const Rgba before = session.pixel(LogicalLeft + 40, 50);

  session.folder.writeAtlas("red.atlas", Blue);

  session.engine.assets().pollNow();
  session.frames(3);

  CHECK(before == Red);
  CHECK(session.pixel(LogicalLeft + 40, 50) == Blue);
}

TEST_CASE("an atlas too large for a texture is not drawn and the frames keep running") {
  Session session;

  session.folder.writeAtlas("huge.atlas", Blue, 16385);
  session.spawnSprite(session.red, 0);
  session.spawnSprite(session.engine.assets().load<Atlas>("huge.atlas"), 1);

  session.frames(5);

  CHECK(session.pixel(LogicalLeft + 40, 50) == Red);
}

TEST_CASE("pipelined: a tile edit stays drawn on the frames of both snapshot instances") {
  Session session(true);

  const oly::ecs::Entity chunk = session.spawnChunk(0);

  session.frames(6);

  std::vector<Rgba> drawn;
  std::vector<Rgba> expected;

  for (const bool filled : {false, true, false, true}) {
    session.setFirstTile(chunk, filled ? 0 : EmptyTile);
    session.frames(3);

    for (uint32_t frame = 0; frame < 4; ++frame) {
      session.frames(1);
      drawn.push_back(session.pixel(LogicalLeft + 2, 2));
      expected.push_back(filled ? Red : Black);
    }
  }

  CHECK(drawn == expected);
}
