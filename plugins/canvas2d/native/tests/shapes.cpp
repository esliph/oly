#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "oly/canvas2d/canvas.hpp"

using oly::canvas2d::Canvas;
using oly::math::Vector2;
using oly::render2d::Color;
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
