#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>

#include "oly/canvas2d/canvas.hpp"

using oly::assets::Handle;
using oly::canvas2d::Canvas;
using oly::canvas2d::RibbonPoint;
using oly::math::Vector2;
using oly::render2d::Atlas;
using oly::render2d::Color;
using oly::render2d::Sampling;
using oly::render2d::TriangleList;

namespace {

  constexpr Color Red{255, 0, 0, 255};
  constexpr Color Blue{0, 0, 255, 255};

  std::vector<std::pair<float, float>> positionsOf(const TriangleList& triangles) {
    std::vector<std::pair<float, float>> positions;

    for (const oly::render2d::Vertex& vertex : triangles.vertices) {
      positions.emplace_back(vertex.x, vertex.y);
    }

    return positions;
  }

  using Positions = std::vector<std::pair<float, float>>;
  using Indices = std::vector<uint32_t>;

  bool hasFiniteCoordinates(const TriangleList& triangles) {
    for (const oly::render2d::Vertex& vertex : triangles.vertices) {
      if (!std::isfinite(vertex.x) || !std::isfinite(vertex.y)) {
        return false;
      }
    }

    return true;
  }

  struct SpriteFixture {
    TriangleList triangles;
    Canvas canvas{triangles};
    Atlas atlas{.rectangles = {{8, 4, 16, 12}}, .width = 32, .height = 32, .pixels = {}, .revision = 1};
    Handle<Atlas> handle{{1, 1}};
  };

}

TEST_CASE("a triangle appends three vertices and its indices follow the list") {
  TriangleList triangles;
  Canvas canvas(triangles);

  canvas.triangle({{0.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}}, {Red, Blue, Red});
  canvas.triangle({{2.0f, 2.0f}, {3.0f, 2.0f}, {2.0f, 3.0f}}, Red);

  CHECK(positionsOf(triangles) == Positions{{0.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}, {2.0f, 2.0f}, {3.0f, 2.0f}, {2.0f, 3.0f}});
  CHECK(triangles.indices == Indices{0, 1, 2, 3, 4, 5});
  CHECK(triangles.vertices[1].color == Blue);
  CHECK(triangles.vertices[3].color == Red);
}

TEST_CASE("a quad is two triangles that share the first and third points") {
  TriangleList triangles;
  Canvas canvas(triangles);

  canvas.quad({{0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}}, Red);

  CHECK(positionsOf(triangles) == Positions{{0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}});
  CHECK(triangles.indices == Indices{0, 1, 2, 0, 2, 3});
}

TEST_CASE("a polygon is a fan from its first point") {
  TriangleList triangles;
  Canvas canvas(triangles);
  const std::array<Vector2, 5> points{{{0.0f, 0.0f}, {2.0f, 0.0f}, {3.0f, 1.0f}, {1.0f, 2.0f}, {-1.0f, 1.0f}}};

  canvas.polygon(points, Red);

  CHECK(triangles.vertices.size() == 5);
  CHECK(triangles.indices == Indices{0, 1, 2, 0, 2, 3, 0, 3, 4});
}

TEST_CASE("an ellipse is a fan around its center") {
  TriangleList triangles;
  Canvas canvas(triangles);

  canvas.ellipse({10.0f, 20.0f}, {3.0f, 2.0f}, Red, Blue, 4);

  const std::array<Vector2, 5> expected{{{10.0f, 20.0f}, {13.0f, 20.0f}, {10.0f, 22.0f}, {7.0f, 20.0f}, {10.0f, 18.0f}}};

  REQUIRE(triangles.vertices.size() == 5);

  for (size_t index = 0; index < expected.size(); ++index) {
    CHECK(triangles.vertices[index].x == doctest::Approx(expected[index].x).epsilon(1e-5));
    CHECK(triangles.vertices[index].y == doctest::Approx(expected[index].y).epsilon(1e-5));
  }

  CHECK(triangles.indices == Indices{0, 1, 2, 0, 2, 3, 0, 3, 4, 0, 4, 1});
  CHECK(triangles.vertices[0].color == Red);
  CHECK(triangles.vertices[1].color == Blue);
}

TEST_CASE("an ellipse has 32 segments by default") {
  TriangleList triangles;
  Canvas canvas(triangles);

  canvas.ellipse({0.0f, 0.0f}, {1.0f, 1.0f}, Red);

  CHECK(triangles.vertices.size() == 33);
  CHECK(triangles.indices.size() == 96);
}

TEST_CASE("every one-color overload takes a braced color") {
  TriangleList triangles;
  Canvas canvas(triangles);
  const std::array<Vector2, 3> points{{{0.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}}};

  canvas.triangle({{0, 0}, {1, 0}, {1, 1}}, {255, 0, 0, 255});
  canvas.quad({{0, 0}, {1, 0}, {1, 1}, {0, 1}}, {255, 0, 0, 255});
  canvas.polygon(points, {255, 0, 0, 255});
  canvas.ellipse({0, 0}, {1, 1}, {255, 0, 0, 255});

  CHECK(triangles.vertices.size() == 3 + 4 + 3 + 33);
}

TEST_CASE("a line is a quad along its segment") {
  TriangleList triangles;
  Canvas canvas(triangles);

  canvas.line({0.0f, 0.0f}, {10.0f, 0.0f}, 4.0f, Red, Blue);

  CHECK(positionsOf(triangles) == Positions{{0.0f, 2.0f}, {10.0f, 2.0f}, {10.0f, -2.0f}, {0.0f, -2.0f}});
  CHECK(triangles.vertices[0].color == Red);
  CHECK(triangles.vertices[1].color == Blue);
  CHECK(triangles.vertices[2].color == Blue);
  CHECK(triangles.vertices[3].color == Red);
}

TEST_CASE("a line from a point to itself adds nothing") {
  TriangleList triangles;
  Canvas canvas(triangles);

  canvas.line({3.0f, 3.0f}, {3.0f, 3.0f}, 4.0f, Red);

  CHECK(triangles.vertices.empty());
  CHECK(triangles.batches.empty());
}

TEST_CASE("a ribbon is a strip mitred by the average of the neighbor directions") {
  TriangleList triangles;
  Canvas canvas(triangles);
  const std::array<RibbonPoint, 3> points{{{{0.0f, 0.0f}, 2.0f, Red}, {{10.0f, 0.0f}, 2.0f, Red}, {{10.0f, 10.0f}, 2.0f, Blue}}};

  canvas.ribbon(points);

  REQUIRE(triangles.vertices.size() == 6);
  CHECK(triangles.indices.size() == 12);
  CHECK(triangles.vertices[2].x == doctest::Approx(9.2929f));
  CHECK(triangles.vertices[2].y == doctest::Approx(0.7071f));
  CHECK(triangles.vertices[3].x == doctest::Approx(10.7071f));
  CHECK(triangles.vertices[3].y == doctest::Approx(-0.7071f));
  CHECK(triangles.vertices[5].color == Blue);
}

TEST_CASE("a ribbon of fewer than two points adds nothing") {
  TriangleList triangles;
  Canvas canvas(triangles);
  const std::array<RibbonPoint, 1> points{{{{0.0f, 0.0f}, 2.0f, Red}}};

  canvas.ribbon({});
  canvas.ribbon(points);

  CHECK(triangles.vertices.empty());
  CHECK(triangles.batches.empty());
}

TEST_CASE("a ribbon with repeated points or a full turn back keeps finite coordinates") {
  const std::vector<std::vector<Vector2>> paths = {
    {{0.0f, 0.0f}, {0.0f, 0.0f}, {10.0f, 0.0f}},
    {{5.0f, 5.0f}, {5.0f, 5.0f}, {5.0f, 5.0f}},
    {{0.0f, 0.0f}, {10.0f, 0.0f}, {0.0f, 0.0f}},
  };

  for (const std::vector<Vector2>& path : paths) {
    TriangleList triangles;
    Canvas canvas(triangles);
    std::vector<RibbonPoint> points;

    for (const Vector2& position : path) {
      points.push_back({position, 2.0f, Red});
    }

    canvas.ribbon(points);

    CHECK(triangles.vertices.size() == 6);
    CHECK(hasFiniteCoordinates(triangles));
  }
}

TEST_CASE("a sprite takes the texels of its rectangle") {
  SpriteFixture fixture;

  fixture.canvas.sprite(fixture.handle, fixture.atlas, 0, {0.0f, 0.0f}, {16.0f, 12.0f}, 0.0f, Red);

  REQUIRE(fixture.triangles.vertices.size() == 4);
  CHECK(fixture.triangles.vertices[0].u == 8.0f);
  CHECK(fixture.triangles.vertices[0].v == 4.0f);
  CHECK(fixture.triangles.vertices[2].u == 24.0f);
  CHECK(fixture.triangles.vertices[2].v == 16.0f);
}

TEST_CASE("a linear sprite stays half a texel inside its rectangle") {
  SpriteFixture fixture;

  fixture.canvas.setSampling(Sampling::Linear);
  fixture.canvas.sprite(fixture.handle, fixture.atlas, 0, {0.0f, 0.0f}, {16.0f, 12.0f}, 0.0f, Red);

  REQUIRE(fixture.triangles.vertices.size() == 4);
  CHECK(fixture.triangles.vertices[0].u == 8.5f);
  CHECK(fixture.triangles.vertices[0].v == 4.5f);
  CHECK(fixture.triangles.vertices[2].u == 23.5f);
  CHECK(fixture.triangles.vertices[2].v == 15.5f);
}

TEST_CASE("a sprite turns as a Sprite does") {
  SpriteFixture fixture;

  fixture.canvas.sprite(fixture.handle, fixture.atlas, 0, {0.0f, 0.0f}, {10.0f, 4.0f}, std::numbers::pi_v<float> / 2.0f, Red);

  REQUIRE(fixture.triangles.vertices.size() == 4);
  CHECK(fixture.triangles.vertices[0].x == doctest::Approx(2.0f));
  CHECK(fixture.triangles.vertices[0].y == doctest::Approx(-5.0f));
}

TEST_CASE("a sprite past the atlas's rectangles adds nothing") {
  SpriteFixture fixture;

  fixture.canvas.sprite(fixture.handle, fixture.atlas, 1, {0.0f, 0.0f}, {16.0f, 12.0f}, 0.0f, Red);

  CHECK(fixture.triangles.vertices.empty());
  CHECK(fixture.triangles.batches.empty());
}

TEST_CASE("a sprite after a solid shape opens a batch with its atlas") {
  SpriteFixture fixture;

  fixture.canvas.line({0.0f, 0.0f}, {1.0f, 0.0f}, 1.0f, Red);
  fixture.canvas.sprite(fixture.handle, fixture.atlas, 0, {0.0f, 0.0f}, {16.0f, 12.0f}, 0.0f, Red);

  REQUIRE(fixture.triangles.batches.size() == 2);
  CHECK(fixture.triangles.batches[0].atlas.isNull());
  CHECK(fixture.triangles.batches[1].atlas == fixture.handle);
}

TEST_CASE("an image takes its whole rectangle, also with linear") {
  SpriteFixture fixture;

  fixture.canvas.setSampling(Sampling::Linear);
  fixture.canvas.image(fixture.handle, {8, 4, 16, 12}, {0.0f, 0.0f}, {16.0f, 12.0f}, 0.0f, Red);

  REQUIRE(fixture.triangles.vertices.size() == 4);
  CHECK(fixture.triangles.vertices[0].u == 8.0f);
  CHECK(fixture.triangles.vertices[0].v == 4.0f);
  CHECK(fixture.triangles.vertices[2].u == 24.0f);
  CHECK(fixture.triangles.vertices[2].v == 16.0f);
  CHECK(fixture.triangles.batches[0].atlas == fixture.handle);
}

TEST_CASE("an image turns as a sprite does") {
  SpriteFixture sprite;
  SpriteFixture image;
  const float angle = std::numbers::pi_v<float> / 2.0f;

  sprite.canvas.sprite(sprite.handle, sprite.atlas, 0, {0.0f, 0.0f}, {10.0f, 4.0f}, angle, Red);
  image.canvas.image(image.handle, {8, 4, 16, 12}, {0.0f, 0.0f}, {10.0f, 4.0f}, angle, Red);

  CHECK(positionsOf(image.triangles) == positionsOf(sprite.triangles));
}

TEST_CASE("a canvas gives back its sampling and space") {
  TriangleList triangles;
  Canvas canvas(triangles);

  CHECK(canvas.sampling() == Sampling::Nearest);
  CHECK(canvas.space() == oly::render2d::Space::World);

  canvas.setSampling(Sampling::Linear);
  canvas.setSpace(oly::render2d::Space::Screen);

  CHECK(canvas.sampling() == Sampling::Linear);
  CHECK(canvas.space() == oly::render2d::Space::Screen);
}
