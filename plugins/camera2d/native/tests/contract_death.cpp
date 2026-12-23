// Each case breaks a contract of camera2d and must trigger OLY_ASSERT with the required substrings; it only exists with asserts
// enabled. Same protocol as the ecs contract_death.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/camera2d/bounds.hpp"
#include "oly/camera2d/plugin.hpp"
#include "oly/camera2d/view.hpp"
#include "oly/core/assert.hpp"
#include "oly/essentials2d/schema.generated.hpp"

namespace {

  struct Case {
    const char* name;
    void (*run)();
    std::vector<const char*> required;
  };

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

  void viewportNotSet() {
    oly::camera2d::screenToWorld(oly::camera2d::Camera{0.0f, 0.0f, 1.0f}, oly::camera2d::Viewport{}, {0.0f, 0.0f});
  }

  void zoomRangeInvalid() {
    const oly::camera2d::CameraRules rules{.settings = {.minimumZoom = 0.0f}};

    oly::camera2d::advanceCamera(oly::camera2d::Camera{0.0f, 0.0f, 1.0f}, {}, rules, 1.0f / 60.0f);
  }

  void boundsInverted() {
    const oly::camera2d::CameraBounds bounds{10.0f, 0.0f, 0.0f, 10.0f};

    oly::camera2d::insideBounds(oly::camera2d::Camera{0.0f, 0.0f, 1.0f}, bounds, oly::camera2d::Viewport{640.0f, 360.0f});
  }

  void boundsWithoutViewport() {
    const oly::camera2d::CameraBounds bounds{0.0f, 0.0f, 10.0f, 10.0f};

    oly::camera2d::insideBounds(oly::camera2d::Camera{0.0f, 0.0f, 1.0f}, bounds, oly::camera2d::Viewport{});
  }

  void twoTargets() {
    oly::ecs::World world;
    oly::app::Engine engine(world);

    engine.installPlugin<oly::camera2d::Plugin>();
    engine.declareAction(oly::camera2d::pan.id);
    engine.declareAction(oly::camera2d::zoomIn.id);
    engine.declareAction(oly::camera2d::zoomOut.id);

    world.spawn(oly::essentials2d::WorldTransform{}, oly::camera2d::CameraTarget{});
    world.spawn(oly::essentials2d::WorldTransform{}, oly::camera2d::CameraTarget{});

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

}

int main(int argumentCount, char** arguments) {
  static const std::vector<Case> cases = {
    {"viewport_not_set", viewportNotSet, {"screenToWorld", "Viewport"}},
    {"zoom_range_invalid", zoomRangeInvalid, {"SimulationSettings", "minimumZoom"}},
    {"bounds_inverted", boundsInverted, {"CameraBounds", "minX"}},
    {"bounds_without_viewport", boundsWithoutViewport, {"CameraBounds", "Viewport"}},
    {"two_targets", twoTargets, {"trySingle", "WorldTransform"}},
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
