// Each case breaks a contract of crowd2d and must trigger OLY_ASSERT with the required substrings; it only exists with asserts
// enabled. Same protocol as the ecs contract_death.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <vector>

#include "oly/core/assert.hpp"
#include "oly/crowd2d/flocking.hpp"
#include "oly/crowd2d/point_grid.hpp"

namespace {

  struct Point {
    float x;
    float y;
  };

  constexpr float Infinity = std::numeric_limits<float>::infinity();
  constexpr float NotANumber = std::numeric_limits<float>::quiet_NaN();

  const std::vector<const char*>* g_required = nullptr;

  void handler(const char* message) noexcept {
    std::fprintf(stderr, "%s\n", message);

    if (g_required) {
      for (const char* needle : *g_required) {
        if (!std::strstr(message, needle)) {
          std::fprintf(stderr, "message missing the required substring: \"%s\"\n", needle);
          std::fflush(stderr);
          std::_Exit(2);
        }
      }
    }

    std::fflush(stderr);
    std::_Exit(0);
  }

  void search(const oly::crowd2d::PointGrid<Point>& grid, const oly::math::Vector2& center, float radius) {
    grid.forEachWithin(center, radius, [](const Point&) {});
  }

  void cellSizeZero() {
    oly::crowd2d::PointGrid<Point> grid(0.0f);
  }

  void cellSizeInfinite() {
    oly::crowd2d::PointGrid<Point> grid(Infinity);
  }

  void addNotFinite() {
    oly::crowd2d::PointGrid<Point> grid(1.0f);

    grid.add({NotANumber, 0.0f});
  }

  void addTooFar() {
    oly::crowd2d::PointGrid<Point> grid(1.0f);

    grid.add({0.0f, 2e9f});
  }

  void searchCenterNotFinite() {
    oly::crowd2d::PointGrid<Point> grid(1.0f);

    search(grid, {Infinity, 0.0f}, 1.0f);
  }

  void searchCenterTooFar() {
    oly::crowd2d::PointGrid<Point> grid(1.0f);

    search(grid, {2e9f, 0.0f}, 1.0f);
  }

  void searchRadiusNegative() {
    oly::crowd2d::PointGrid<Point> grid(1.0f);

    search(grid, {0.0f, 0.0f}, -1.0f);
  }

  void searchRadiusInfinite() {
    oly::crowd2d::PointGrid<Point> grid(1.0f);

    search(grid, {0.0f, 0.0f}, Infinity);
  }

  void searchAfterAdd() {
    oly::crowd2d::PointGrid<Point> grid(1.0f);

    grid.add({0.0f, 0.0f});
    search(grid, {0.0f, 0.0f}, 1.0f);
  }

  void searchAfterClear() {
    oly::crowd2d::PointGrid<Point> grid(1.0f);

    grid.clear();
    search(grid, {0.0f, 0.0f}, 1.0f);
  }

  void separationZeroReach() {
    oly::crowd2d::separation({0.0f, 0.0f}, {1.0f, 0.0f}, 0.0f);
  }

  void flockZeroReach() {
    oly::crowd2d::Flock flock({0.0f, 0.0f}, {0.0f, 0.0f}, 0.0f);
  }

  struct Case {
    const char* name;
    void (*run)();
    std::vector<const char*> required;
  };

}

int main(int argumentCount, char** arguments) {
  static const std::vector<Case> cases = {
    {"cell_size_zero", cellSizeZero, {"PointGrid: cellSize=0 is not finite and above 0"}},
    {"cell_size_infinite", cellSizeInfinite, {"PointGrid: cellSize=inf is not finite and above 0"}},
    {"add_not_finite", addNotFinite, {"PointGrid::add: (nan, 0) is not finite or is more than 2^30 cells from the origin"}},
    {"add_too_far", addTooFar, {"PointGrid::add: (0, 2e+09) is not finite or is more than 2^30 cells from the origin"}},
    {"search_center_not_finite", searchCenterNotFinite, {"PointGrid::forEachWithin: center (inf, 0) is not finite or is more than 2^30 cells from the origin"}},
    {"search_center_too_far", searchCenterTooFar, {"PointGrid::forEachWithin: center (2e+09, 0) is not finite or is more than 2^30 cells from the origin"}},
    {"search_radius_negative", searchRadiusNegative, {"PointGrid::forEachWithin: radius=-1 is not finite and at least 0"}},
    {"search_radius_infinite", searchRadiusInfinite, {"PointGrid::forEachWithin: radius=inf is not finite and at least 0"}},
    {"search_after_add", searchAfterAdd, {"PointGrid::forEachWithin: no build after the last add or clear"}},
    {"search_after_clear", searchAfterClear, {"PointGrid::forEachWithin: no build after the last add or clear"}},
    {"separation_zero_reach", separationZeroReach, {"separation: reach=0 is not above 0"}},
    {"flock_zero_reach", flockZeroReach, {"Flock: separationReach=0 is not above 0"}},
  };

  if (argumentCount != 2) {
    std::fprintf(stderr, "usage: contract_death <case>\n");
    return 64;
  }

  for (const Case& testCase : cases) {
    if (std::strcmp(testCase.name, arguments[1]) != 0) {
      continue;
    }

    g_required = &testCase.required;
    oly::core::setAssertHandler(&handler);

    testCase.run();

    std::fprintf(stderr, "assert did not fire\n");

    return 1;
  }

  std::fprintf(stderr, "unknown case: %s\n", arguments[1]);

  return 64;
}
