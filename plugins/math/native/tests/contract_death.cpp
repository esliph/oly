// Each case breaks a contract of math and must trigger OLY_ASSERT with the required substrings; it only exists with asserts
// enabled. Same protocol as the ecs contract_death.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "oly/core/assert.hpp"
#include "oly/math/aiming.hpp"
#include "oly/math/curves.hpp"
#include "oly/math/random.hpp"
#include "oly/math/spring.hpp"
#include "oly/math/vector.hpp"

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

  void smoothstepEqualEdges() {
    oly::math::smoothstep(1.0f, 1.0f, 0.5f);
  }

  void turnTowardsNegativeMaxTurn() {
    oly::math::turnTowards(0.0f, 1.0f, -1.0f);
  }

  void approachNegativeRate() {
    oly::math::approach(-1.0f, 1.0f);
  }

  void approachNegativeDeltaTime() {
    oly::math::approach(1.0f, -1.0f);
  }

  void moveTowardsNegativeMaxDistance() {
    oly::math::moveTowards(0.0f, 1.0f, -1.0f);
  }

  void moveTowardsVectorNegativeMaxDistance() {
    oly::math::moveTowards(oly::math::Vector2{0.0f, 0.0f}, oly::math::Vector2{1.0f, 0.0f}, -1.0f);
  }

  void wrapEmptyRange() {
    oly::math::wrap(0.0f, 1.0f, 1.0f);
  }

  void fractionEqualEdges() {
    oly::math::fraction(1.0f, 1.0f, 0.5f);
  }

  void remapEqualEdges() {
    oly::math::remap(0.5f, 1.0f, 1.0f, 0.0f, 1.0f);
  }

  void normalizeZero() {
    oly::math::normalize(oly::math::Vector2{0.0f, 0.0f});
  }

  void normalizeVector3Zero() {
    oly::math::normalize(oly::math::Vector3{0.0f, 0.0f, 0.0f});
  }

  void belowZeroCount() {
    oly::math::Random random{1};

    oly::math::below(random, 0);
  }

  void interceptTimeZeroSpeed() {
    oly::math::interceptTime({1.0f, 0.0f}, {0.0f, 0.0f}, 0.0f);
  }

  void springStepZeroFrequency() {
    oly::math::springStep(0.0f, 1.0f, 1.0f);
  }

  void springStepNegativeDeltaTime() {
    oly::math::springStep(1.0f, 1.0f, -1.0f);
  }

  void springStepDampingOutOfRange() {
    oly::math::springStep(1.0f, 2.0f, 1.0f);
  }

  struct Case {
    const char* name;
    void (*run)();
    std::vector<const char*> required;
  };

}

int main(int argumentCount, char** arguments) {
  static const std::vector<Case> cases = {
    {"smoothstep_equal_edges", smoothstepEqualEdges, {"smoothstep:", "low"}},
    {"turn_towards_negative_max_turn", turnTowardsNegativeMaxTurn, {"turnTowards:", "maxTurn"}},
    {"approach_negative_rate", approachNegativeRate, {"approach:", "rate"}},
    {"approach_negative_delta_time", approachNegativeDeltaTime, {"approach:", "deltaTime"}},
    {"move_towards_negative_max_distance", moveTowardsNegativeMaxDistance, {"moveTowards:", "maxDistance"}},
    {"move_towards_vector_negative_max_distance", moveTowardsVectorNegativeMaxDistance, {"moveTowards:", "maxDistance"}},
    {"wrap_empty_range", wrapEmptyRange, {"wrap:", "low"}},
    {"fraction_equal_edges", fractionEqualEdges, {"fraction:", "low"}},
    {"remap_equal_edges", remapEqualEdges, {"remap:", "fromLow"}},
    {"normalize_zero", normalizeZero, {"normalize:", "length 0"}},
    {"normalize_vector3_zero", normalizeVector3Zero, {"normalize:", "math::Vector3 has length 0"}},
    {"below_zero_count", belowZeroCount, {"below:", "count"}},
    {"intercept_time_zero_speed", interceptTimeZeroSpeed, {"interceptTime:", "projectileSpeed"}},
    {"spring_step_zero_frequency", springStepZeroFrequency, {"springStep:", "frequency"}},
    {"spring_step_negative_delta_time", springStepNegativeDeltaTime, {"springStep:", "deltaTime"}},
    {"spring_step_damping_out_of_range", springStepDampingOutOfRange, {"springStep:", "damping"}},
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
