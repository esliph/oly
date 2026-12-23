// Each case violates a contract of the canvas and must trigger OLY_ASSERT with the required substrings; it only exists
// with asserts enabled. Same protocol as the ecs contract_death.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "oly/canvas2d/canvas.hpp"
#include "oly/core/assert.hpp"

namespace {

  using oly::canvas2d::Canvas;
  using oly::math::Vector2;
  using oly::render2d::Color;
  using oly::render2d::TriangleList;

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

  void polygonOfTwoPoints() {
    TriangleList triangles;
    Canvas canvas(triangles);
    const std::array<Vector2, 2> points{{{0.0f, 0.0f}, {1.0f, 0.0f}}};

    canvas.polygon(points, Color{255, 0, 0, 255});
  }

  void polygonColorCount() {
    TriangleList triangles;
    Canvas canvas(triangles);
    const std::array<Vector2, 3> points{{{0.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}}};
    const std::array<Color, 2> colors{{{255, 0, 0, 255}, {0, 255, 0, 255}}};

    canvas.polygon(points, colors);
  }

  void ellipseOfTwoSegments() {
    TriangleList triangles;
    Canvas canvas(triangles);

    canvas.ellipse({0.0f, 0.0f}, {1.0f, 1.0f}, {255, 0, 0, 255}, 2);
  }

  struct Case {
    const char* name;
    void (*run)();
    std::vector<const char*> required;
  };

}

int main(int argumentCount, char** arguments) {
  static const std::vector<Case> cases = {
    {"polygon_two_points", polygonOfTwoPoints, {"polygon:", "points"}},
    {"polygon_color_count", polygonColorCount, {"polygon:", "colors"}},
    {"ellipse_two_segments", ellipseOfTwoSegments, {"ellipse:", "segments"}},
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
