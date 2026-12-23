// Each case builds an Engine with the plugin, breaks one contract of the collision detection and must trigger OLY_ASSERT with
// the required substrings; it only exists with asserts enabled. Same protocol as the ecs contract_death.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "collision_fixture.hpp"
#include "oly/core/assert.hpp"

namespace {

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

  void colliderTwoShapes() {
    CollisionFixture fixture;

    fixture.world.spawn(oly::essentials2d::Position{0.0f, 0.0f}, oly::shapes2d::CircleShape{oly::shapes2d::Circle{1.0f}}, oly::shapes2d::BoxShape{oly::shapes2d::Box{1.0f, 1.0f}}, AcceptAll);

    fixture.step(2);
  }

  void colliderNoShape() {
    CollisionFixture fixture;

    fixture.world.spawn(oly::essentials2d::Position{0.0f, 0.0f}, AcceptAll);

    fixture.step(2);
  }

  void colliderNonFiniteBounds() {
    CollisionFixture fixture;

    fixture.spawnCircle(std::nanf(""), 0.0f, 1.0f);

    fixture.step(2);
  }

  void cellSizeNotPositive() {
    CollisionFixture fixture;

    fixture.world.resource<oly::physics2d::ColliderSettings>().cellSize = 0.0f;

    fixture.step(2);
  }

  void penetrationSlopInvalid() {
    CollisionFixture fixture;

    fixture.world.resource<oly::physics2d::ColliderSettings>().penetrationSlop = -1.0f;

    fixture.step(2);
  }

  void indexContainingPointNotFinite() {
    CollisionFixture fixture;
    std::vector<oly::ecs::Entity> found;

    fixture.step();
    fixture.index().containing(std::nanf(""), 0.0f, UINT32_MAX, found);
  }

  void indexOverlappingShapeNotFinite() {
    CollisionFixture fixture;
    std::vector<oly::ecs::Entity> found;

    fixture.step();
    fixture.index().overlapping(oly::shapes2d::WorldCircle{std::nanf(""), 0.0f, 1.0f}, UINT32_MAX, found);
  }

  void indexOverlappingCapsuleEndNotFinite() {
    CollisionFixture fixture;
    std::vector<oly::ecs::Entity> found;

    fixture.step();
    fixture.index().overlapping(oly::shapes2d::WorldCapsule{0.0f, 0.0f, std::nanf(""), 0.0f, 1.0f}, UINT32_MAX, found);
  }

  void indexRaycastDirectionNotUnit() {
    CollisionFixture fixture;

    fixture.step();
    fixture.index().raycast(oly::shapes2d::Ray{0.0f, 0.0f, 0.0f, 0.0f}, 100.0f, UINT32_MAX);
  }

  void indexRaycastOriginNotFinite() {
    CollisionFixture fixture;

    fixture.step();
    fixture.index().raycast(oly::shapes2d::Ray{std::nanf(""), 0.0f, 1.0f, 0.0f}, 100.0f, UINT32_MAX);
  }

  struct Case {
    const char* name;
    void (*run)();
    std::vector<const char*> required;
  };

}

int main(int argumentCount, char** arguments) {
  static const std::vector<Case> cases = {
    {"collider_two_shapes", colliderTwoShapes, {"detectContacts", "e=", "physics2d::Collider"}},
    {"collider_no_shape", colliderNoShape, {"detectContacts", "e=", "physics2d::Collider"}},
    {"collider_non_finite_bounds", colliderNonFiniteBounds, {"detectContacts", "e=", "not finite"}},
    {"cell_size_not_positive", cellSizeNotPositive, {"detectContacts", "ColliderSettings", "cellSize"}},
    {"penetration_slop_invalid", penetrationSlopInvalid, {"resolveContacts", "ColliderSettings", "penetrationSlop"}},
    {"index_containing_point_not_finite", indexContainingPointNotFinite, {"ColliderIndex::containing", "not finite"}},
    {"index_overlapping_shape_not_finite", indexOverlappingShapeNotFinite, {"ColliderIndex::overlapping", "not finite"}},
    {"index_overlapping_capsule_end_not_finite", indexOverlappingCapsuleEndNotFinite, {"ColliderIndex::overlapping", "WorldCapsule", "not finite"}},
    {"index_raycast_direction_not_unit", indexRaycastDirectionNotUnit, {"ColliderIndex::raycast", "direction"}},
    {"index_raycast_origin_not_finite", indexRaycastOriginNotFinite, {"ColliderIndex::raycast", "not finite"}},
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
