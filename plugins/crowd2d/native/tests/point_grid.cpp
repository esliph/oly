#include "oly/crowd2d/point_grid.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "alloc_counter.hpp"

namespace {

  using oly::crowd2d::PointGrid;
  using oly::math::Vector2;

  struct Point {
    float x;
    float y;
    uint32_t id;
    float tag;
  };

  struct Planar {
    float x;
    float y;
  };

  struct Spatial {
    float x;
    float y;
    float z;
  };

  struct Whole {
    int x;
    int y;
  };

  struct Named {
    float x;
    float y;
    std::string name;
  };

  static_assert(oly::crowd2d::detail::GridPoint<Planar>);
  static_assert(!oly::crowd2d::detail::GridPoint<Spatial>);
  static_assert(!oly::crowd2d::detail::GridPoint<Whole>);
  static_assert(!oly::crowd2d::detail::GridPoint<Named>);

  float tagOf(uint32_t id) {
    return static_cast<float>(id) * 0.5f;
  }

  Point makePoint(float x, float y, uint32_t id) {
    return Point{x, y, id, tagOf(id)};
  }

  float wholeNear(std::mt19937& generator, float offset) {
    return offset + static_cast<float>(static_cast<int32_t>(generator() % 401) - 200);
  }

  std::vector<Point> randomPoints(std::mt19937& generator, uint32_t count, float offset, uint32_t firstId = 0) {
    std::vector<Point> points;

    for (uint32_t index = 0; index < count; ++index) {
      const float x = index % 97 == 96 ? 1e8f : wholeNear(generator, offset);
      const float y = wholeNear(generator, offset);

      points.push_back(makePoint(x, y, firstId + index));
    }

    return points;
  }

  void fill(PointGrid<Point>& grid, const std::vector<Point>& points) {
    grid.clear();

    for (const Point& point : points) {
      grid.add(point);
    }

    grid.build();
  }

  std::vector<uint32_t> idsWithin(const PointGrid<Point>& grid, const Vector2& center, float radius) {
    std::vector<uint32_t> ids;

    grid.forEachWithin(center, radius, [&](const Point& point) {
      ids.push_back(point.id);
    });

    return ids;
  }

  std::vector<uint32_t> sorted(std::vector<uint32_t> ids) {
    std::sort(ids.begin(), ids.end());

    return ids;
  }

  std::vector<uint32_t> idsByLoop(const std::vector<Point>& points, const Vector2& center, float radius) {
    std::vector<uint32_t> ids;

    for (const Point& point : points) {
      const double offsetX = static_cast<double>(point.x) - center.x;
      const double offsetY = static_cast<double>(point.y) - center.y;

      if (offsetX * offsetX + offsetY * offsetY <= static_cast<double>(radius) * radius) {
        ids.push_back(point.id);
      }
    }

    return ids;
  }

  std::vector<uint32_t> idsOf(const std::vector<Point>& points) {
    std::vector<uint32_t> ids;

    for (const Point& point : points) {
      ids.push_back(point.id);
    }

    return ids;
  }

}

TEST_CASE("a search finds the same set as a loop over every point") {
  std::mt19937 generator(11);
  size_t hits = 0;

  for (const float cellSize : {0.37f, 4.0f, 30.0f, 1000.0f}) {
    PointGrid<Point> grid(cellSize);

    for (const float offset : {0.0f, -5000.0f, 1e6f, 1e8f}) {
      for (const uint32_t count : {0u, 1u, 2u, 63u, 64u, 65u, 1000u}) {
        const std::vector<Point> points = randomPoints(generator, count, offset);

        fill(grid, points);

        for (uint32_t search = 0; search < 60; ++search) {
          const Vector2 center{wholeNear(generator, offset), wholeNear(generator, offset)};
          const float radii[] = {0.0f, 5.0f, 25.0f, static_cast<float>(generator() % 301), 2e8f};
          const float radius = radii[search % 5];

          const std::vector<uint32_t> expected = idsByLoop(points, center, radius);

          CAPTURE(cellSize);
          CAPTURE(offset);
          CAPTURE(count);
          CAPTURE(radius);
          CHECK(sorted(idsWithin(grid, center, radius)) == expected);

          hits += expected.size();
        }
      }
    }
  }

  CHECK(hits > 0);
}

TEST_CASE("a point on the border is found") {
  struct Border {
    float centerX;
    float pointX;
    float radius;
    float cellSize;
  };

  constexpr Border Borders[] = {{1.0f, -1e-20f, 1.0f, 1.0f}, {0.3f, -0.7f, 1.0f, 0.1f}, {16777216.0f, 16777210.0f, 6.0f, 0.5f}};

  for (const Border& border : Borders) {
    PointGrid<Point> grid(border.cellSize);

    fill(grid, {makePoint(border.pointX, 0.0f, 0)});

    CAPTURE(border.centerX);
    CHECK(idsWithin(grid, {border.centerX, 0.0f}, border.radius) == std::vector<uint32_t>{0});
  }

  PointGrid<Point> grid(1.0f);

  fill(grid, {makePoint(3.0f, 4.0f, 0)});

  CHECK(idsWithin(grid, {0.0f, 0.0f}, 5.0f) == std::vector<uint32_t>{0});
  CHECK(idsWithin(grid, {0.0f, 0.0f}, std::nextafter(5.0f, 0.0f)).empty());
}

TEST_CASE("a search wider than the table visits each point once") {
  std::mt19937 generator(12);
  const std::vector<Point> points = randomPoints(generator, 1000, 200.0f);
  PointGrid<Point> grid(1.0f);

  fill(grid, points);

  CHECK(sorted(idsWithin(grid, {200.0f, 200.0f}, 1e30f)) == idsOf(points));
}

TEST_CASE("every point at one place is visited") {
  PointGrid<Point> grid(4.0f);
  std::vector<Point> points;

  for (uint32_t id = 0; id < 500; ++id) {
    points.push_back(makePoint(7.0f, 7.0f, id));
  }

  fill(grid, points);

  CHECK(sorted(idsWithin(grid, {7.0f, 7.0f}, 0.0f)) == idsOf(points));
}

TEST_CASE("a rebuild holds only the current points") {
  std::mt19937 generator(13);
  PointGrid<Point> grid(30.0f);
  uint32_t firstId = 0;

  for (const uint32_t count : {1000u, 3u, 1025u}) {
    const std::vector<Point> points = randomPoints(generator, count, 0.0f, firstId);

    fill(grid, points);

    CHECK(sorted(idsWithin(grid, {0.0f, 0.0f}, 2e8f)) == idsOf(points));
    CHECK(grid.size() == count);

    firstId += count;
  }
}

TEST_CASE("without clear the earlier points stay") {
  PointGrid<Point> grid(4.0f);

  fill(grid, {makePoint(1.0f, 1.0f, 0)});
  grid.add(makePoint(2.0f, 2.0f, 1));
  grid.build();

  CHECK(sorted(idsWithin(grid, {0.0f, 0.0f}, 10.0f)) == std::vector<uint32_t>{0, 1});
}

TEST_CASE("a search with nothing to find visits nothing") {
  PointGrid<Point> neverFilled(4.0f);

  PointGrid<Point> builtEmpty(4.0f);
  builtEmpty.build();

  PointGrid<Point> farAway(4.0f);
  fill(farAway, {makePoint(1.0f, 1.0f, 0), makePoint(-30.0f, 8.0f, 1)});

  CHECK(idsWithin(neverFilled, {0.0f, 0.0f}, 100.0f).empty());
  CHECK(idsWithin(builtEmpty, {0.0f, 0.0f}, 100.0f).empty());
  CHECK(idsWithin(farAway, {1e6f, 1e6f}, 100.0f).empty());
}

TEST_CASE("size is the count of the last build") {
  PointGrid<Point> grid(4.0f);

  CHECK(grid.size() == 0);

  fill(grid, {makePoint(1.0f, 1.0f, 0), makePoint(2.0f, 2.0f, 1)});

  CHECK(grid.size() == 2);

  grid.clear();

  CHECK(grid.size() == 2);
}

TEST_CASE("the same calls give the same order of visits") {
  std::mt19937 generator(14);
  const std::vector<Point> earlier = randomPoints(generator, 700, 0.0f);
  const std::vector<Point> points = randomPoints(generator, 300, 0.0f);

  PointGrid<Point> fresh(30.0f);
  PointGrid<Point> reused(30.0f);

  fill(reused, earlier);
  fill(fresh, points);
  fill(reused, points);

  CHECK(idsWithin(fresh, {10.0f, -20.0f}, 150.0f) == idsWithin(reused, {10.0f, -20.0f}, 150.0f));
  CHECK(!idsWithin(fresh, {10.0f, -20.0f}, 150.0f).empty());
}

TEST_CASE("a visit carries the data of its point") {
  std::mt19937 generator(15);
  PointGrid<Point> grid(30.0f);
  uint32_t visits = 0;

  fill(grid, randomPoints(generator, 1000, 0.0f));

  grid.forEachWithin({0.0f, 0.0f}, 2e8f, [&](const Point& point) {
    CHECK(point.tag == tagOf(point.id));
    ++visits;
  });

  CHECK(visits == 1000);
}

TEST_CASE("a warm grid does not allocate") {
  std::mt19937 generator(16);
  const std::vector<Point> points = randomPoints(generator, 1000, 0.0f);
  PointGrid<Point> grid(4.0f);
  uint32_t visits = 0;

  const auto step = [&] {
    fill(grid, points);

    grid.forEachWithin({0.0f, 0.0f}, 50.0f, [&](const Point&) {
      ++visits;
    });
  };

  step();

  const size_t before = allocationCount();

  step();
  step();

  const size_t after = allocationCount();

  CHECK(after == before);
  CHECK(visits > 0);
}
