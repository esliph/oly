#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "atlas_file.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/native_host/window.hpp"
#include "oly/render2d/atlas.hpp"
#include "oly/render2d/plugin.hpp"
#include "oly/render2d/triangles.hpp"
#include "target_capture.hpp"

using oly::app::Engine;
using oly::assets::Handle;
using oly::essentials2d::Position;
using oly::native_host::installWindow;
using oly::native_host::Window;
using oly::render2d::Atlas;
using oly::render2d::AtlasRectangle;
using oly::render2d::Blend;
using oly::render2d::Color;
using oly::render2d::EmptyTile;
using oly::render2d::Sampling;
using oly::render2d::Space;
using oly::render2d::Sprite;
using oly::render2d::TileChunk;
using oly::render2d::TriangleList;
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

      write(file, bytes);

      if (existed) {
        std::filesystem::last_write_time(file, previous + std::chrono::seconds(2));
      }
    }

    void writeAtlasOfTwoTexels(const char* name, Rgba left, Rgba right) const {
      const std::array<AtlasRectangle, 1> rectangles{{{0, 0, 2, 1}}};
      const std::array<Rgba, 2> pixels{left, right};

      write(path_ / name, render2d_testing::makeAtlasFile(rectangles, 2, 1, pixels));
    }

   private:
    static void write(const std::filesystem::path& file, const std::vector<std::byte>& bytes) {
      std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
  };

  struct Box {
    float left;
    float top;
    float right;
    float bottom;
  };

  struct Look {
    Color color{255, 0, 0, 255};
    int16_t layer = 0;
    Blend blend = Blend::Alpha;
    Space space = Space::World;
    Sampling sampling = Sampling::Nearest;
    Handle<Atlas> atlas = {};
    Box texels = {0.0f, 0.0f, 0.0f, 0.0f};
  };

  void addBatch(TriangleList& triangles, uint32_t indexCount, const Look& look) {
    const uint32_t firstIndex = static_cast<uint32_t>(triangles.indices.size()) - indexCount;

    triangles.batches.push_back({look.atlas, firstIndex, indexCount, look.layer, look.blend, look.sampling, look.space});
  }

  void addQuad(TriangleList& triangles, const Box& box, const Look& look = {}) {
    const uint32_t first = static_cast<uint32_t>(triangles.vertices.size());

    triangles.vertices.push_back({box.left, box.top, look.texels.left, look.texels.top, look.color});
    triangles.vertices.push_back({box.right, box.top, look.texels.right, look.texels.top, look.color});
    triangles.vertices.push_back({box.right, box.bottom, look.texels.right, look.texels.bottom, look.color});
    triangles.vertices.push_back({box.left, box.bottom, look.texels.left, look.texels.bottom, look.color});

    for (const uint32_t corner : {0u, 1u, 2u, 0u, 2u, 3u}) {
      triangles.indices.push_back(first + corner);
    }

    addBatch(triangles, 6, look);
  }

  struct Shapes {
    TriangleList list;
  };

  void extractShapes(oly::app::FrameRes<const Shapes> shapes, oly::app::ExtractInto<TriangleList> triangles) {
    *triangles = shapes->list;
  }

  bool isNear(Rgba found, Rgba expected) {
    const auto close = [](uint8_t left, uint8_t right) { return std::abs(left - right) <= 1; };

    return close(found.red, expected.red) && close(found.green, expected.green) && close(found.blue, expected.blue) && close(found.alpha, expected.alpha);
  }

  struct Session {
    AssetFolder folder;
    oly::ecs::World world;
    Engine engine;
    Handle<Atlas> red;
    Handle<Atlas> green;
    Shapes& shapes = engine.insertFrameResource(Shapes{});
    double time = 0.0;

    explicit Session(bool pipelined = false)
      : engine(world, {.deterministicAssets = true, .assetRoot = folder.root(), .pipelined = pipelined}) {
      folder.writeAtlas("red.atlas", Red);
      folder.writeAtlas("green.atlas", Green);

      installWindow(engine, Window({"draw", 320, 200})).setLogicalSize({160, 200});
      engine.installPlugin<oly::essentials2d::Plugin>();
      engine.installPlugin<oly::render2d::Plugin>();
      render2d_testing::addTargetCapture<oly::app::Render>(engine);
      engine.addSystem<&extractShapes>(oly::app::Extract{}, "extractShapes");

      red = engine.assets().load<Atlas>("red.atlas");
      green = engine.assets().load<Atlas>("green.atlas");
    }

    void spawnSprite(Handle<Atlas> atlas, int16_t layer, float depth = 0.0f) {
      world.spawn(Position{40.0f, 50.0f}, Sprite{atlas, 0, 10.0f, 10.0f, 255, 255, 255, 255, layer, depth});
    }

    void spawnSpriteOnFirstTile(Handle<Atlas> atlas, int16_t layer) {
      world.spawn(Position{2.0f, 2.0f}, Sprite{atlas, 0, 4.0f, 4.0f, 255, 255, 255, 255, layer, 0.0f});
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

TEST_CASE("a solid batch is drawn in its vertex color") {
  Session session;

  addQuad(session.shapes.list, {30.0f, 40.0f, 50.0f, 60.0f});

  session.frames(3);

  CHECK(session.pixel(LogicalLeft + 40, 50) == Red);
  CHECK(session.pixel(LogicalLeft + 60, 50) == Black);
}

TEST_CASE("three vertex colors mix inside a triangle") {
  Session session;
  TriangleList& list = session.shapes.list;

  list.vertices = {{10.0f, 10.0f, 0.0f, 0.0f, {255, 0, 0, 255}}, {100.0f, 10.0f, 0.0f, 0.0f, {0, 255, 0, 255}}, {10.0f, 100.0f, 0.0f, 0.0f, {0, 0, 255, 255}}};
  list.indices = {0, 1, 2};
  addBatch(list, 3, {});

  session.frames(3);

  const Rgba middle = session.pixel(LogicalLeft + 40, 40);

  for (const uint8_t channel : {middle.red, middle.green, middle.blue}) {
    CHECK(channel > 60);
    CHECK(channel < 110);
  }
}

TEST_CASE("in one layer a batch covers the sprites, and the sprites cover the chunks") {
  Session session;

  session.spawnChunk(0);
  session.spawnSpriteOnFirstTile(session.green, 0);
  session.frames(3);

  const Rgba withoutBatch = session.pixel(LogicalLeft + 2, 2);

  addQuad(session.shapes.list, {0.0f, 0.0f, 4.0f, 4.0f}, {.color = {0, 0, 255, 255}});
  session.frames(2);

  CHECK(withoutBatch == Green);
  CHECK(session.pixel(LogicalLeft + 2, 2) == Blue);
}

TEST_CASE("a batch is under a sprite of a higher layer and over one of a lower layer") {
  Session session;

  session.spawnSpriteOnFirstTile(session.green, 1);
  session.spawnSprite(session.green, -1);
  addQuad(session.shapes.list, {0.0f, 0.0f, 4.0f, 4.0f});
  addQuad(session.shapes.list, {35.0f, 45.0f, 45.0f, 55.0f});

  session.frames(3);

  CHECK(session.pixel(LogicalLeft + 2, 2) == Green);
  CHECK(session.pixel(LogicalLeft + 40, 50) == Red);
}

TEST_CASE("alpha blends and additive adds") {
  Session session;

  session.spawnSprite(session.green, 0);
  addQuad(session.shapes.list, {35.0f, 45.0f, 40.0f, 55.0f}, {.color = {255, 0, 0, 128}});
  addQuad(session.shapes.list, {40.0f, 45.0f, 45.0f, 55.0f}, {.color = {200, 0, 0, 128}, .blend = Blend::Additive});

  session.frames(3);

  CHECK(isNear(session.pixel(LogicalLeft + 37, 50), {128, 127, 0, 255}));
  CHECK(isNear(session.pixel(LogicalLeft + 42, 50), {100, 255, 0, 255}));
}

TEST_CASE("World follows the View and Screen does not") {
  Session session;

  session.engine.frameResource<View>() = View{2.0f, ViewCenter{40.0f, 50.0f}};
  addQuad(session.shapes.list, {38.0f, 48.0f, 42.0f, 52.0f});
  addQuad(session.shapes.list, {8.0f, 8.0f, 12.0f, 12.0f}, {.color = {0, 0, 255, 255}, .space = Space::Screen});

  session.frames(3);

  CHECK(session.pixel(160, 100) == Red);
  CHECK(session.pixel(LogicalLeft + 10, 10) == Blue);
}

TEST_CASE("both spaces are clipped by the letterbox") {
  Session session;

  addQuad(session.shapes.list, {-50.0f, 90.0f, 200.0f, 110.0f}, {.space = Space::Screen});
  addQuad(session.shapes.list, {-50.0f, 140.0f, 200.0f, 160.0f});

  session.frames(3);

  CHECK(session.pixel(LogicalLeft + 20, 100) == Red);
  CHECK(session.pixel(10, 100) == Black);

  CHECK(session.pixel(LogicalLeft + 20, 150) == Red);
  CHECK(session.pixel(10, 150) == Black);
}

TEST_CASE("linear mixes two texels and nearest does not") {
  Session session;

  session.folder.writeAtlasOfTwoTexels("texels.atlas", Red, Green);

  const Handle<Atlas> texels = session.engine.assets().load<Atlas>("texels.atlas");
  const Look nearest{.color = {255, 255, 255, 255}, .atlas = texels, .texels = {0.0f, 0.0f, 2.0f, 1.0f}};
  Look linear = nearest;

  linear.sampling = Sampling::Linear;
  addQuad(session.shapes.list, {10.0f, 40.0f, 30.0f, 60.0f}, nearest);
  addQuad(session.shapes.list, {10.0f, 80.0f, 30.0f, 100.0f}, linear);

  session.frames(3);

  const Rgba sharp = session.pixel(LogicalLeft + 20, 50);
  const Rgba smooth = session.pixel(LogicalLeft + 20, 90);

  CHECK(sharp == Green);

  CHECK(smooth.red > 60);
  CHECK(smooth.red < 195);
  CHECK(smooth.green > 60);
  CHECK(smooth.green < 195);
}

TEST_CASE("an atlas named only by a batch is drawn") {
  Session session;

  addQuad(session.shapes.list, {30.0f, 40.0f, 50.0f, 60.0f}, {.color = {255, 255, 255, 255}, .atlas = session.green, .texels = {0.0f, 0.0f, 2.0f, 2.0f}});

  session.frames(3);

  CHECK(session.pixel(LogicalLeft + 40, 50) == Green);
}

TEST_CASE("a batch with an atlas not loaded leaves the next batch drawn") {
  Session session;

  addQuad(session.shapes.list, {10.0f, 10.0f, 20.0f, 20.0f}, {.atlas = session.engine.assets().load<Atlas>("missing.atlas")});
  addQuad(session.shapes.list, {30.0f, 40.0f, 50.0f, 60.0f});

  session.frames(3);

  CHECK(session.pixel(LogicalLeft + 15, 15) == Black);
  CHECK(session.pixel(LogicalLeft + 40, 50) == Red);
}

TEST_CASE("pipelined: the batches are drawn on the frames of both snapshot instances") {
  std::vector<std::vector<Rgba>> drawnByMode;

  for (const bool pipelined : {false, true}) {
    Session session(pipelined);
    std::vector<Rgba> drawn;

    addQuad(session.shapes.list, {30.0f, 40.0f, 50.0f, 60.0f});
    session.frames(6);

    for (uint32_t frame = 0; frame < 4; ++frame) {
      session.frames(1);
      drawn.push_back(session.pixel(LogicalLeft + 40, 50));
    }

    drawnByMode.push_back(drawn);
  }

  CHECK(drawnByMode[0] == std::vector<Rgba>(4, Red));
  CHECK(drawnByMode[1] == drawnByMode[0]);
}
