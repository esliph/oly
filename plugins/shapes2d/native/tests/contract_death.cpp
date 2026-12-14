// Each case poses a shape with one negative size and must trigger OLY_ASSERT with the required substrings; it only exists
// with asserts enabled. Same protocol as the ecs contract_death.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "oly/core/assert.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/shapes2d/geometry.hpp"

namespace {
  using oly::essentials2d::WorldTransform;

  constexpr WorldTransform Identity{0.0f, 0.0f, 0.0f, 1.0f, 1.0f};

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

  void poseCircleNegativeRadius() {
    oly::shapes2d::pose(oly::shapes2d::Circle{-1.0f}, Identity);
  }

  void poseBoxNegativeHalfWidth() {
    oly::shapes2d::pose(oly::shapes2d::Box{-1.0f, 1.0f}, Identity);
  }

  void poseAxisAlignedNegativeHalfHeight() {
    oly::shapes2d::poseAxisAligned(oly::shapes2d::Box{1.0f, -1.0f}, Identity);
  }

  void poseCapsuleNegativeHalfLength() {
    oly::shapes2d::pose(oly::shapes2d::Capsule{-1.0f, 1.0f}, Identity);
  }

  struct Case {
    const char* name;
    void (*run)();
    std::vector<const char*> required;
  };
}

int main(int argumentCount, char** arguments) {
  static const std::vector<Case> cases = {
    {"pose_circle_negative_radius", poseCircleNegativeRadius, {"pose", "shapes2d::Circle", "negative"}},
    {"pose_box_negative_half_width", poseBoxNegativeHalfWidth, {"pose", "shapes2d::Box", "negative"}},
    {"pose_axis_aligned_negative_half_height", poseAxisAlignedNegativeHalfHeight, {"poseAxisAligned", "shapes2d::Box", "negative"}},
    {"pose_capsule_negative_half_length", poseCapsuleNegativeHalfLength, {"pose", "shapes2d::Capsule", "negative"}},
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
