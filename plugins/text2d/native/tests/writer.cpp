#include "oly/text2d/writer.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

#include "font_file.hpp"
#include "oly/assets/memory_source.hpp"
#include "oly/assets/server.hpp"
#include "oly/canvas2d/canvas.hpp"
#include "oly/ecs/world.hpp"
#include "oly/render2d/atlas.hpp"
#include "oly/text2d/font.hpp"
#include "oly/text2d/text.hpp"

using oly::assets::Assets;
using oly::assets::AssetServer;
using oly::assets::Handle;
using oly::canvas2d::Canvas;
using oly::math::Vector2;
using oly::render2d::Atlas;
using oly::render2d::AtlasRectangle;
using oly::render2d::Blend;
using oly::render2d::Sampling;
using oly::render2d::Space;
using oly::render2d::TriangleList;
using oly::render2d::Vertex;
using oly::text2d::Align;
using oly::text2d::Font;
using oly::text2d::Glyph;
using oly::text2d::measure;
using oly::text2d::TextStyle;
using oly::text2d::Writer;

// Another asset type on the font's file, to make the atlas dependency of a font fail.
struct Note {
  int value = 0;
};

template <>
struct oly::core::Identity<Note> {
  static constexpr std::string_view qualifiedName = "text2d_test::Note";
};

namespace {

  constexpr std::string_view FontFile = "font.ttf";

  std::expected<void, std::string> loadNote(oly::assets::LoadContext&, Note&) {
    return {};
  }

  struct Fixture {
    oly::ecs::World world;
    oly::assets::MemorySource source;
    AssetServer server;
    TriangleList triangles;
    Canvas canvas{triangles};

    Fixture()
      : server(world, {.loaderThreads = 0, .deterministic = true}, [this] { return &source; }) {
      oly::text2d::registerFontLoaders(server);
      server.registerLoader<Note>(".ttf", loadNote);
      source.write(std::string(FontFile), text2d_testing::fontBytes());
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

    const Assets<Font>& fonts() {
      return world.resource<Assets<Font>>();
    }

    const Font& font(Handle<Font> handle) {
      const Font* found = fonts().get(handle);

      REQUIRE_MESSAGE(found != nullptr, server.error(handle.untyped));

      return *found;
    }

    void write(Handle<Font> handle, std::string_view text, Vector2 position, const TextStyle& style = {}) {
      Writer(canvas, server, fonts()).write(handle, text, position, style);
    }

    // The top left vertex of the letter at this place in the list.
    const Vertex& cornerOf(size_t letter) const {
      return triangles.vertices.at(4 * letter);
    }
  };

  float distanceToMultiple(float value, float step) {
    return std::abs(value - std::round(value / step) * step);
  }

}

TEST_CASE("a letter lands on the baseline") {
  Fixture fixture;
  const Handle<Font> handle = fixture.load("#20");
  const Glyph& glyph = fixture.font(handle).glyphOf(U'A');
  const AtlasRectangle& rectangle = glyph.rectangle;

  fixture.write(handle, "A", {24.0f, 40.0f});

  REQUIRE(fixture.triangles.vertices.size() == 4);

  const Vertex& topLeft = fixture.triangles.vertices[0];
  const Vertex& bottomRight = fixture.triangles.vertices[2];

  CHECK(topLeft.x == doctest::Approx(24.0f + glyph.offset.x));
  CHECK(topLeft.y == doctest::Approx(40.0f + glyph.offset.y));
  CHECK(bottomRight.x == doctest::Approx(24.0f + glyph.offset.x + static_cast<float>(rectangle.width)));
  CHECK(bottomRight.y == doctest::Approx(40.0f + glyph.offset.y + static_cast<float>(rectangle.height)));
  CHECK(topLeft.u == static_cast<float>(rectangle.x));
  CHECK(topLeft.v == static_cast<float>(rectangle.y));
  CHECK(bottomRight.u == static_cast<float>(rectangle.x + rectangle.width));
  CHECK(bottomRight.v == static_cast<float>(rectangle.y + rectangle.height));
}

TEST_CASE("align places each line") {
  for (const Align align : {Align::Left, Align::Center, Align::Right}) {
    CAPTURE(static_cast<int>(align));

    Fixture fixture;
    const Handle<Font> handle = fixture.load("#20");
    const Font& font = fixture.font(handle);
    const float offset = font.glyphOf(U'A').offset.x;
    const float share = align == Align::Left ? 0.0f : align == Align::Center ? 0.5f :
                                                                               1.0f;

    fixture.write(handle, "AAAA\nA", {100.0f, 40.0f}, {.align = align});

    REQUIRE(fixture.triangles.vertices.size() == 20);
    CHECK(fixture.cornerOf(0).x == doctest::Approx(100.0f - share * measure(font, "AAAA", {}).x + offset));
    CHECK(fixture.cornerOf(4).x == doctest::Approx(100.0f - share * measure(font, "A", {}).x + offset));
  }
}

TEST_CASE("tracking and size match measure") {
  Fixture fixture;
  const Handle<Font> handle = fixture.load("#20");
  const Font& font = fixture.font(handle);
  const TextStyle style{.size = 30.0f, .tracking = 3.0f};
  const Glyph& last = font.glyphOf(U'C');

  fixture.write(handle, "ABC", {10.0f, 40.0f}, style);

  REQUIRE(fixture.triangles.vertices.size() == 12);

  const float lastPen = fixture.cornerOf(2).x - last.offset.x * 1.5f;

  CHECK(lastPen + last.advance * 1.5f == doctest::Approx(10.0f + measure(font, "ABC", style).x));
}

TEST_CASE("a line break goes down one line height") {
  Fixture fixture;
  const Handle<Font> handle = fixture.load("#20");

  fixture.write(handle, "A\nA", {0.0f, 40.0f});

  REQUIRE(fixture.triangles.vertices.size() == 8);
  CHECK(fixture.cornerOf(1).y - fixture.cornerOf(0).y == doctest::Approx(fixture.font(handle).lineHeight));
  CHECK(fixture.cornerOf(1).x == doctest::Approx(fixture.cornerOf(0).x));
}

TEST_CASE("Screen snaps and World does not") {
  for (const Space space : {Space::Screen, Space::World}) {
    CAPTURE(static_cast<int>(space));

    Fixture fixture;
    const Handle<Font> handle = fixture.load("#20");
    const Glyph& glyph = fixture.font(handle).glyphOf(U'A');

    fixture.canvas.setSpace(space);
    fixture.write(handle, "AAA", {24.3f, 40.6f}, {.size = 10.0f});

    REQUIRE(fixture.triangles.vertices.size() == 12);

    for (size_t letter = 0; letter < 3; ++letter) {
      const float originX = fixture.cornerOf(letter).x - glyph.offset.x * 0.5f;
      const float originY = fixture.cornerOf(letter).y - glyph.offset.y * 0.5f;
      const bool isSnapped = distanceToMultiple(originX, 0.5f) < 0.001f && distanceToMultiple(originY, 0.5f) < 0.001f;

      CHECK(isSnapped == (space == Space::Screen));
    }
  }
}

TEST_CASE("write gives the canvas back") {
  Fixture fixture;
  const Handle<Font> handle = fixture.load("#20");

  fixture.canvas.setLayer(5);
  fixture.canvas.setBlend(Blend::Additive);
  fixture.canvas.setSpace(Space::Screen);
  fixture.write(handle, "A", {0.0f, 0.0f});

  REQUIRE(fixture.triangles.batches.size() == 1);
  CHECK(fixture.triangles.batches[0].layer == 5);
  CHECK(fixture.triangles.batches[0].blend == Blend::Additive);
  CHECK(fixture.triangles.batches[0].space == Space::Screen);
  CHECK(fixture.triangles.batches[0].sampling == Sampling::Linear);
  CHECK(fixture.canvas.sampling() == Sampling::Nearest);
}

TEST_CASE("two fonts between shapes keep their own batches") {
  Fixture fixture;
  const Handle<Font> small = fixture.load("#20");
  const Handle<Font> large = fixture.load("#40");

  fixture.canvas.line({0.0f, 0.0f}, {1.0f, 0.0f}, 1.0f, {255, 0, 0, 255});
  fixture.write(small, "A", {0.0f, 20.0f});
  fixture.write(large, "A", {0.0f, 60.0f});
  fixture.canvas.line({0.0f, 0.0f}, {1.0f, 0.0f}, 1.0f, {255, 0, 0, 255});

  REQUIRE(fixture.triangles.batches.size() == 4);
  CHECK(fixture.triangles.batches[0].atlas.isNull());
  CHECK(fixture.triangles.batches[1].atlas == fixture.server.dependency<Atlas>(small, 0));
  CHECK(fixture.triangles.batches[2].atlas == fixture.server.dependency<Atlas>(large, 0));
  CHECK(fixture.triangles.batches[3].atlas.isNull());
  CHECK(fixture.triangles.batches[3].sampling == Sampling::Nearest);
}

TEST_CASE("one text is one batch and a space adds no vertex") {
  Fixture fixture;
  const Handle<Font> handle = fixture.load("#20");

  fixture.write(handle, "A A\nA", {0.0f, 20.0f});

  CHECK(fixture.triangles.vertices.size() == 12);
  CHECK(fixture.triangles.batches.size() == 1);
}

TEST_CASE("a font not ready draws nothing") {
  Fixture fixture;
  const Handle<Font> stale = fixture.load("#20");
  const Handle<Font> failed = fixture.load("#0");

  fixture.server.release(stale.untyped);
  fixture.step();

  const Handle<Font> loading = fixture.server.load<Font>(std::string(FontFile) + "#21");

  for (const Handle<Font> handle : {Handle<Font>{}, stale, failed, loading}) {
    fixture.write(handle, "A", {0.0f, 0.0f});
  }

  CHECK(fixture.triangles.vertices.empty());
  CHECK(fixture.triangles.batches.empty());
}

TEST_CASE("a font whose atlas could not load draws nothing") {
  Fixture fixture;

  fixture.server.load<Note>(std::string(FontFile) + "#atlas:20");
  fixture.step();

  const Handle<Font> handle = fixture.load("#20");

  REQUIRE(fixture.fonts().get(handle) != nullptr);
  REQUIRE(fixture.server.dependency<Atlas>(handle, 0).isNull());

  fixture.write(handle, "A", {0.0f, 0.0f});

  CHECK(fixture.triangles.vertices.empty());
}

TEST_CASE("a control character or an invalid byte draws the box and a line break does not") {
  Fixture fixture;
  const Handle<Font> handle = fixture.load("#20");
  const Font& font = fixture.font(handle);

  fixture.write(handle, "A\r\n\t\x80", {0.0f, 40.0f});

  REQUIRE(fixture.triangles.vertices.size() == 16);
  CHECK(fixture.cornerOf(1).u == static_cast<float>(font.missing.rectangle.x));
  CHECK(fixture.cornerOf(2).u == static_cast<float>(font.missing.rectangle.x));
  CHECK(fixture.cornerOf(3).u == static_cast<float>(font.missing.rectangle.x));
  CHECK(fixture.cornerOf(2).y - fixture.cornerOf(1).y == doctest::Approx(font.lineHeight));
}
