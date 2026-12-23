#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "atlas_file.hpp"
#include "font_file.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/canvas2d/canvas.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/native_host/window.hpp"
#include "oly/render2d/atlas.hpp"
#include "oly/render2d/plugin.hpp"
#include "oly/text2d/font.hpp"
#include "oly/text2d/plugin.hpp"
#include "oly/text2d/writer.hpp"
#include "target_capture.hpp"

using oly::app::Engine;
using oly::assets::Handle;
using oly::essentials2d::Position;
using oly::math::Vector2;
using oly::native_host::installWindow;
using oly::native_host::Window;
using oly::render2d::Atlas;
using oly::render2d::AtlasRectangle;
using oly::render2d::Sprite;
using oly::render2d::TriangleList;
using oly::text2d::Font;
using oly::text2d::Glyph;
using render2d_testing::Rgba;

namespace {

  constexpr Rgba Red{255, 0, 0, 255};
  constexpr Rgba Green{0, 255, 0, 255};

  // The logical area of the window below starts here, in window pixels, at scale 1.
  constexpr uint32_t LogicalLeft = 80;
  constexpr Vector2 TextPosition{10.0f, 120.0f};

  class AssetFolder {
   private:
    std::filesystem::path path_;

   public:
    AssetFolder()
      : path_(std::filesystem::temp_directory_path() / "oly-text2d-draw") {
      std::filesystem::remove_all(path_);
      std::filesystem::create_directories(path_);
      std::filesystem::copy_file(text2d_testing::FontPath, path_ / "font.ttf");

      const std::array<AtlasRectangle, 1> rectangles{{{0, 0, 2, 2}}};
      const std::vector<std::byte> atlas = render2d_testing::makeAtlasFile(rectangles, 2, 2, Red);

      std::ofstream(path_ / "red.atlas", std::ios::binary).write(reinterpret_cast<const char*>(atlas.data()), static_cast<std::streamsize>(atlas.size()));
    }

    ~AssetFolder() {
      std::filesystem::remove_all(path_);
    }

    AssetFolder(const AssetFolder&) = delete;
    AssetFolder& operator=(const AssetFolder&) = delete;

    std::string root() const {
      return path_.string();
    }
  };

  struct Title {
    Handle<Font> font;
  };

  void extractTitle(oly::app::FrameRes<const Title> title, oly::app::Res<const oly::assets::AssetServer> server, oly::app::Res<const oly::assets::Assets<Font>> fonts, oly::app::ExtractInto<TriangleList> triangles) {
    oly::canvas2d::Canvas canvas(*triangles);
    canvas.setSpace(oly::render2d::Space::Screen);
    canvas.setLayer(10);

    oly::text2d::Writer writer(canvas, *server, *fonts);
    writer.write(title->font, "HH", TextPosition, {.color = {0, 255, 0, 255}});
  }

  struct Session {
    AssetFolder folder;
    oly::ecs::World world;
    Engine engine;
    Title& title = engine.insertFrameResource(Title{});
    double time = 0.0;

    explicit Session(bool pipelined)
      : engine(world, {.deterministicAssets = true, .assetRoot = folder.root(), .pipelined = pipelined}) {
      installWindow(engine, Window({"draw", 320, 200})).setLogicalSize({160, 200});
      engine.installPlugin<oly::essentials2d::Plugin>();
      engine.installPlugin<oly::render2d::Plugin>();
      engine.installPlugin<oly::text2d::Plugin>();
      render2d_testing::addTargetCapture<oly::app::Render>(engine);
      engine.addSystem<&extractTitle>(oly::app::Extract{}, "extractTitle");

      title.font = engine.assets().load<Font>("font.ttf#40");
      world.spawn(Position{80.0f, 100.0f}, Sprite{engine.assets().load<Atlas>("red.atlas"), 0, 160.0f, 200.0f, 255, 255, 255, 255, 0, 0.0f});
    }

    void frames(uint32_t count) {
      for (uint32_t frame = 0; frame < count; ++frame) {
        engine.frame(time);
        time += 1.0 / 60;
      }
    }

    Rgba pixel(float x, float y) {
      return render2d_testing::capturedPixel(engine, LogicalLeft + static_cast<uint32_t>(x), static_cast<uint32_t>(y));
    }
  };

}

TEST_CASE("text is drawn in its color over a sprite of a lower layer") {
  for (const bool pipelined : {false, true}) {
    CAPTURE(pipelined);

    Session session(pipelined);
    session.frames(4);

    const Font* font = session.engine.world().resource<oly::assets::Assets<Font>>().get(session.title.font);

    REQUIRE(font != nullptr);

    const Glyph& letter = font->glyphOf(U'H');
    // The ink starts one texel inside the rectangle; a stem of this pixel font is a fifth of the letter wide.
    const float left = TextPosition.x + letter.offset.x + 1.0f;
    const float top = TextPosition.y + letter.offset.y + 1.0f;
    const float inkWidth = static_cast<float>(letter.rectangle.width) - 2.0f;
    const float inkHeight = static_cast<float>(letter.rectangle.height) - 2.0f;

    for (uint32_t frame = 0; frame < 2; ++frame) {
      CHECK(session.pixel(left + inkWidth / 10.0f, top + inkHeight / 5.0f) == Green);
      CHECK(session.pixel(left + (inkWidth + letter.advance) / 2.0f, top + inkHeight / 5.0f) == Red);

      session.frames(1);
    }
  }
}
