#include "oly/text2d/font.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "font_file.hpp"
#include "oly/app/engine.hpp"
#include "oly/assets/memory_source.hpp"
#include "oly/assets/server.hpp"
#include "oly/ecs/world.hpp"
#include "oly/render2d/atlas.hpp"
#include "oly/render2d/plugin.hpp"
#include "oly/text2d/plugin.hpp"

using oly::assets::AssetEvent;
using oly::assets::AssetEventKind;
using oly::assets::Assets;
using oly::assets::AssetServer;
using oly::assets::Handle;
using oly::assets::LoadState;
using oly::render2d::Atlas;
using oly::render2d::AtlasRectangle;
using oly::text2d::Font;
using oly::text2d::Glyph;
using text2d_testing::fontBytes;

namespace {

  constexpr std::string_view FontFile = "font.ttf";

  struct Fixture {
    oly::ecs::World world;
    oly::assets::MemorySource source;
    AssetServer server;

    Fixture()
      : server(world, {.loaderThreads = 0, .deterministic = true}, [this] { return &source; }) {
      oly::text2d::registerFontLoaders(server);
      source.write(std::string(FontFile), fontBytes());
    }

    void step() {
      server.applyLeases({});
      server.waitForLoads();
    }

    Handle<Font> load(std::string_view label) {
      const Handle<Font> handle = server.load<Font>(std::string(FontFile) + std::string(label));
      step();

      return handle;
    }

    const Font& font(Handle<Font> handle) {
      const Font* found = world.resource<Assets<Font>>().get(handle);

      REQUIRE_MESSAGE(found != nullptr, server.error(handle.untyped));

      return *found;
    }

    const Atlas& atlasOf(Handle<Font> handle) {
      const Atlas* found = world.resource<Assets<Atlas>>().get(server.dependency<Atlas>(handle, 0));

      REQUIRE(found != nullptr);

      return *found;
    }

    bool hasEvent(oly::assets::UntypedHandle handle, AssetEventKind kind) const {
      return std::ranges::any_of(server.events(), [&](const AssetEvent& event) { return event.handle == handle && event.kind == kind; });
    }
  };

  uint8_t alphaAt(const Atlas& atlas, uint32_t x, uint32_t y) {
    return atlas.pixels[(static_cast<size_t>(y) * atlas.width + x) * 4 + 3];
  }

  bool hasInk(const Atlas& atlas, const AtlasRectangle& rectangle) {
    for (uint32_t y = rectangle.y; y < rectangle.y + rectangle.height; ++y) {
      for (uint32_t x = rectangle.x; x < rectangle.x + rectangle.width; ++x) {
        if (alphaAt(atlas, x, y) > 0) {
          return true;
        }
      }
    }

    return false;
  }

  bool hasClearBorder(const Atlas& atlas, const AtlasRectangle& rectangle) {
    const uint32_t right = rectangle.x + rectangle.width - 1;
    const uint32_t bottom = rectangle.y + rectangle.height - 1;

    for (uint32_t x = rectangle.x; x <= right; ++x) {
      if (alphaAt(atlas, x, rectangle.y) != 0 || alphaAt(atlas, x, bottom) != 0) {
        return false;
      }
    }

    for (uint32_t y = rectangle.y; y <= bottom; ++y) {
      if (alphaAt(atlas, rectangle.x, y) != 0 || alphaAt(atlas, right, y) != 0) {
        return false;
      }
    }

    return true;
  }

  bool overlap(const AtlasRectangle& left, const AtlasRectangle& right) {
    return left.x < right.x + right.width && right.x < left.x + left.width && left.y < right.y + right.height && right.y < left.y + left.height;
  }

  std::vector<AtlasRectangle> rectanglesOf(const Font& font) {
    std::vector<AtlasRectangle> rectangles{font.missing.rectangle};

    for (const Glyph& glyph : font.glyphs) {
      if (glyph.rectangle.width > 0) {
        rectangles.push_back(glyph.rectangle);
      }
    }

    return rectangles;
  }

}

TEST_CASE("a font measures its em") {
  Fixture fixture;

  const Font& font = fixture.font(fixture.load("#100"));

  CHECK(font.pixels == 100.0f);
  CHECK(font.ascent == doctest::Approx(103.0f));
  CHECK(font.descent == doctest::Approx(25.0f));
  CHECK(font.lineHeight == doctest::Approx(128.0f));
  CHECK(font.glyphOf(U'A').advance == doctest::Approx(75.0f));
}

TEST_CASE("a font names its atlas") {
  Fixture fixture;

  const Handle<Font> handle = fixture.load("#20");

  CHECK(fixture.atlasOf(handle).revision > 0);
}

TEST_CASE("glyph rectangles hold ink inside a clear border") {
  for (const std::string_view label : {"#20", "#96"}) {
    CAPTURE(label);

    Fixture fixture;
    const Handle<Font> handle = fixture.load(label);
    const Atlas& atlas = fixture.atlasOf(handle);
    const std::vector<AtlasRectangle> rectangles = rectanglesOf(fixture.font(handle));

    REQUIRE(rectangles.size() > 90);

    for (size_t index = 0; index < rectangles.size(); ++index) {
      const AtlasRectangle& rectangle = rectangles[index];

      REQUIRE(rectangle.x + rectangle.width <= atlas.width);
      REQUIRE(rectangle.y + rectangle.height <= atlas.height);
      CHECK(hasClearBorder(atlas, rectangle));
      CHECK(hasInk(atlas, rectangle));

      for (size_t other = index + 1; other < rectangles.size(); ++other) {
        CHECK_FALSE(overlap(rectangle, rectangles[other]));
      }
    }

    bool allWhite = true;

    for (size_t byte = 0; byte < atlas.pixels.size(); byte += 4) {
      allWhite = allWhite && atlas.pixels[byte] == 255 && atlas.pixels[byte + 1] == 255 && atlas.pixels[byte + 2] == 255;
    }

    CHECK(allWhite);
  }
}

TEST_CASE("a space has an advance and no rectangle") {
  Fixture fixture;

  const Glyph& space = fixture.font(fixture.load("#20")).glyphOf(U' ');

  CHECK(space.advance > 0.0f);
  CHECK(space.rectangle.width == 0);
}

TEST_CASE("an unknown code point is the box") {
  Fixture fixture;

  const Handle<Font> handle = fixture.load("#20");
  const Font& font = fixture.font(handle);

  CHECK(&font.glyphOf(0x0416) == &font.missing);
  CHECK(&font.glyphOf(0x0085) == &font.missing);
  CHECK(font.missing.advance > 0.0f);
  CHECK(hasInk(fixture.atlasOf(handle), font.missing.rectangle));
}

TEST_CASE("a range with no glyph still loads") {
  Fixture fixture;

  const Handle<Font> handle = fixture.load("#20,0400-04FF");

  CHECK(fixture.font(handle).codePoints.empty());
  CHECK(fixture.server.stateWithDependencies(handle.untyped) == LoadState::Loaded);
}

TEST_CASE("size 1 loads") {
  Fixture fixture;

  const Handle<Font> handle = fixture.load("#1");
  const Font& font = fixture.font(handle);

  for (const float metric : {font.pixels, font.ascent, font.descent, font.lineHeight, font.missing.advance, font.missing.offset.x, font.missing.offset.y}) {
    CHECK(std::isfinite(metric));
  }

  for (const Glyph& glyph : font.glyphs) {
    CHECK(std::isfinite(glyph.advance));
    CHECK(std::isfinite(glyph.offset.x));
    CHECK(std::isfinite(glyph.offset.y));
  }

  CHECK(hasInk(fixture.atlasOf(handle), font.missing.rectangle));
}

TEST_CASE("a set that does not fit fails") {
  Fixture fixture;

  const Handle<Font> handle = fixture.load("#512,0020-024F");
  const std::string_view error = fixture.server.error(handle.untyped);

  CHECK(fixture.server.state(handle.untyped) == LoadState::Failed);
  CHECK(error.contains("the label \"512,0020-024F\": "));
  CHECK(error.contains(" glyphs at 512 pixels do not fit in an atlas of 4096 x 4096"));
}

TEST_CASE("a file that is not a font fails") {
  const std::vector<std::byte> font = fontBytes();
  const std::string text = "not a font, only some text that is long enough to hold a header";
  std::vector<std::byte> textBytes;

  for (const char character : text) {
    textBytes.push_back(static_cast<std::byte>(character));
  }

  const std::vector<std::vector<std::byte>> contents{
    {},
    {std::byte{0}, std::byte{1}, std::byte{0}},
    textBytes,
    {font.begin(), font.begin() + static_cast<std::ptrdiff_t>(font.size() / 2)},
  };

  for (const std::vector<std::byte>& content : contents) {
    CAPTURE(content.size());

    Fixture fixture;
    fixture.source.write(std::string(FontFile), content);

    const Handle<Font> handle = fixture.load("#20");

    CHECK(fixture.server.state(handle.untyped) == LoadState::Failed);
    CHECK(fixture.server.error(handle.untyped).contains("the file is not a TrueType font"));
  }
}

TEST_CASE("a cut file keeps the old font") {
  Fixture fixture;
  const std::vector<std::byte> whole = fontBytes();

  const Handle<Font> handle = fixture.load("#100");
  const uint64_t firstRevision = fixture.atlasOf(handle).revision;

  fixture.source.write(std::string(FontFile), {whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(whole.size() / 2)});
  fixture.server.pollNow();
  fixture.server.update();

  CHECK(fixture.hasEvent(handle.untyped, AssetEventKind::Failed));
  CHECK(fixture.font(handle).glyphOf(U'A').advance == doctest::Approx(75.0f));
  CHECK(fixture.atlasOf(handle).revision == firstRevision);

  fixture.source.write(std::string(FontFile), whole);
  fixture.server.pollNow();
  fixture.server.update();

  CHECK(fixture.hasEvent(handle.untyped, AssetEventKind::Modified));
  CHECK(fixture.atlasOf(handle).revision > firstRevision);
}

TEST_CASE("a font with no label fails") {
  Fixture fixture;

  const Handle<Font> handle = fixture.load("");

  CHECK(fixture.server.state(handle.untyped) == LoadState::Failed);
  CHECK(fixture.server.error(handle.untyped).contains("the label \"\" is not a font size"));
}

TEST_CASE("a saved font comes back") {
  Fixture saved;
  Fixture restored;

  const Handle<Font> handle = saved.load("#20,0041-005A");
  const oly::assets::LiveAsset live = saved.server.liveAssets().front();

  const auto untyped = restored.server.restoreAsset(live.type, live.path, live.ownerLeases);

  REQUIRE(untyped.has_value());

  restored.step();

  const Handle<Font> back = oly::assets::typed<Font>(*untyped);

  CHECK(restored.server.path(*untyped) == saved.server.path(handle.untyped));
  CHECK(restored.font(back).pixels == 20.0f);
  CHECK(restored.font(back).codePoints == saved.font(handle).codePoints);
  CHECK(restored.atlasOf(back).revision > 0);
}

TEST_CASE("the plugin leaves .atlas loading") {
  oly::ecs::World world;
  oly::app::Engine engine{world, {.deterministicAssets = true, .assetRoot = "."}};

  engine.installPlugin<oly::render2d::Plugin>();
  engine.installPlugin<oly::text2d::Plugin>();

  // Loading a type with no loader for the extension stops with OLY_ASSERT, so reaching Failed proves both exist.
  const Handle<Atlas> atlas = engine.assets().load<Atlas>("missing.atlas");
  const Handle<Font> font = engine.assets().load<Font>("missing.ttf#20");
  engine.assets().applyLeases({});
  engine.assets().waitForLoads();

  CHECK(engine.assets().state(atlas.untyped) == LoadState::Failed);
  CHECK(engine.assets().state(font.untyped) == LoadState::Failed);
}

TEST_CASE("code points of one glyph share its rectangle") {
  Fixture fixture;
  fixture.source.write(std::string(FontFile), text2d_testing::fontBytesWithSharedGlyph());

  const Font& font = fixture.font(fixture.load("#20,0041-0042"));

  REQUIRE(font.codePoints == std::vector<char32_t>{U'A', U'B'});
  CHECK(font.glyphOf(U'A').rectangle.width > 0);
  CHECK(font.glyphOf(U'B').rectangle == font.glyphOf(U'A').rectangle);
}

TEST_CASE("only a font loads the atlas of its file") {
  Fixture fixture;

  const Handle<Atlas> atlas = fixture.server.load<Atlas>(std::string(FontFile) + "#20");
  fixture.step();

  CHECK(fixture.server.state(atlas.untyped) == LoadState::Failed);
  CHECK(fixture.server.error(atlas.untyped).contains("the label \"20\" is not the atlas of a font: load the Font instead"));
}
