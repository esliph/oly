#include <doctest/doctest.h>

#include <cstdint>

#include "oly/canvas2d/canvas.hpp"

using oly::canvas2d::Canvas;
using oly::render2d::Blend;
using oly::render2d::Sampling;
using oly::render2d::Space;
using oly::render2d::TriangleBatch;
using oly::render2d::TriangleList;

namespace {

  void drawTriangle(Canvas& canvas) {
    canvas.triangle({{0.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}}, {255, 0, 0, 255});
  }

}

TEST_CASE("a new Canvas draws on layer 0, with alpha, nearest, in the world and with no atlas") {
  TriangleList triangles;
  Canvas canvas(triangles);

  drawTriangle(canvas);

  REQUIRE(triangles.batches.size() == 1);

  const TriangleBatch& batch = triangles.batches[0];

  CHECK(batch.layer == 0);
  CHECK(batch.blend == Blend::Alpha);
  CHECK(batch.sampling == Sampling::Nearest);
  CHECK(batch.space == Space::World);
  CHECK(batch.atlas.isNull());
}

TEST_CASE("two shapes with one state share a batch") {
  TriangleList triangles;
  Canvas canvas(triangles);

  drawTriangle(canvas);
  drawTriangle(canvas);

  REQUIRE(triangles.batches.size() == 1);
  CHECK(triangles.batches[0].firstIndex == 0);
  CHECK(triangles.batches[0].indexCount == 6);
}

TEST_CASE("a change of layer, blend, sampling or space opens a batch") {
  TriangleList triangles;
  Canvas canvas(triangles);

  drawTriangle(canvas);
  canvas.setLayer(1);
  drawTriangle(canvas);
  canvas.setBlend(Blend::Additive);
  drawTriangle(canvas);
  canvas.setSampling(Sampling::Linear);
  drawTriangle(canvas);
  canvas.setSpace(Space::Screen);
  drawTriangle(canvas);

  REQUIRE(triangles.batches.size() == 5);
  CHECK(triangles.batches[1].layer == 1);
  CHECK(triangles.batches[2].blend == Blend::Additive);
  CHECK(triangles.batches[3].sampling == Sampling::Linear);
  CHECK(triangles.batches[4].space == Space::Screen);
}

TEST_CASE("a setter with no shape after it opens no batch") {
  TriangleList triangles;
  Canvas canvas(triangles);

  drawTriangle(canvas);
  canvas.setLayer(1);
  canvas.setBlend(Blend::Additive);

  CHECK(triangles.batches.size() == 1);
}

TEST_CASE("a second Canvas with the same state joins the last batch") {
  TriangleList triangles;
  Canvas first(triangles);
  Canvas second(triangles);

  drawTriangle(first);
  drawTriangle(second);

  REQUIRE(triangles.batches.size() == 1);
  CHECK(triangles.batches[0].indexCount == 6);
}

TEST_CASE("indices appended by hand with no batch are not absorbed") {
  TriangleList triangles;
  Canvas canvas(triangles);

  drawTriangle(canvas);
  triangles.indices = {0, 1, 2};
  triangles.batches.clear();
  drawTriangle(canvas);

  REQUIRE(triangles.batches.size() == 1);
  CHECK(triangles.batches[0].firstIndex == 3);
  CHECK(triangles.batches[0].indexCount == 3);
}

TEST_CASE("indices appended by hand after a batch end it") {
  TriangleList triangles;
  Canvas canvas(triangles);

  drawTriangle(canvas);
  triangles.indices.insert(triangles.indices.end(), {0, 1, 2});
  drawTriangle(canvas);

  REQUIRE(triangles.batches.size() == 2);
  CHECK(triangles.batches[1].firstIndex == 6);
}
