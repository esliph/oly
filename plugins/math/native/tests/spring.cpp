#include "oly/math/spring.hpp"

#include <doctest/doctest.h>

#include <array>
#include <cmath>

#include "oly/math/schema.generated.hpp"

namespace {

  using oly::math::advanceSpring;
  using oly::math::springStep;
  using oly::math::SpringStep;
  using oly::math::Vector2;

  constexpr int StepsPerSecond = 60;
  constexpr float DeltaTime = 1.0f / StepsPerSecond;

  struct State {
    float value;
    float velocity;
  };

  // The bits of a spring differ between native and web.
  doctest::Approx close(float expected) {
    return doctest::Approx(expected).epsilon(1e-3);
  }

  State advanced(const SpringStep& step, State state, float target) {
    advanceSpring(step, state.value, state.velocity, target);

    return state;
  }

}

TEST_CASE("half a period of an undamped spring ends on the other side of the target") {
  const State state = advanced(springStep(1.0f, 0.0f, 0.5f), State{0.0f, 0.0f}, 1.0f);

  CHECK(state.value == close(2.0f));
  CHECK(state.velocity == close(0.0f));
}

TEST_CASE("many short steps end where one long step does") {
  for (const float damping : std::array{0.2f, 0.5f, 0.999f, 1.0f}) {
    const SpringStep shortStep = springStep(1.0f, damping, DeltaTime);
    State stepped{0.0f, 0.0f};

    for (int step = 0; step < StepsPerSecond; ++step) {
      stepped = advanced(shortStep, stepped, 1.0f);
    }

    const State jumped = advanced(springStep(1.0f, damping, 1.0f), State{0.0f, 0.0f}, 1.0f);

    CAPTURE(damping);
    CHECK(stepped.value == close(jumped.value));
    CHECK(stepped.velocity == close(jumped.velocity));
  }
}

TEST_CASE("a damping of 0.3 passes the target and a damping of 1 from rest never does") {
  const SpringStep loose = springStep(1.0f, 0.3f, DeltaTime);
  const SpringStep critical = springStep(1.0f, 1.0f, DeltaTime);
  State looseState{0.0f, 0.0f};
  State criticalState{0.0f, 0.0f};
  bool passed = false;

  for (int step = 0; step < 3 * StepsPerSecond; ++step) {
    looseState = advanced(loose, looseState, 1.0f);
    criticalState = advanced(critical, criticalState, 1.0f);
    passed = passed || looseState.value > 1.0f;

    REQUIRE(criticalState.value <= 1.0f);
  }

  CHECK(passed);
}

TEST_CASE("a very long step settles the spring at the target") {
  for (const float damping : std::array{0.5f, 1.0f}) {
    const State state = advanced(springStep(2.0f, damping, 1000.0f), State{0.0f, 3.0f}, 1.0f);

    CAPTURE(damping);
    CHECK(std::isfinite(state.value));
    CHECK(std::isfinite(state.velocity));
    CHECK(state.value == close(1.0f));
    CHECK(state.velocity == close(0.0f));
  }
}

TEST_CASE("a step of no time changes nothing") {
  const State state = advanced(springStep(2.0f, 0.5f, 0.0f), State{0.25f, -3.0f}, 1.0f);

  CHECK(state.value == close(0.25f));
  CHECK(state.velocity == close(-3.0f));
}

TEST_CASE("a spring at rest on its target stays there") {
  const State state = advanced(springStep(2.0f, 0.5f, DeltaTime), State{1.0f, 0.0f}, 1.0f);

  CHECK(state.value == 1.0f);
  CHECK(state.velocity == 0.0f);
}

TEST_CASE("the spring of a Vector2 is the spring of each field") {
  const SpringStep step = springStep(2.0f, 0.5f, DeltaTime);
  Vector2 value{0.0f, 5.0f};
  Vector2 velocity{1.0f, -2.0f};
  const Vector2 target{3.0f, -4.0f};

  const State x = advanced(step, State{value.x, velocity.x}, target.x);
  const State y = advanced(step, State{value.y, velocity.y}, target.y);

  advanceSpring(step, value, velocity, target);

  CHECK(value.x == x.value);
  CHECK(value.y == y.value);
  CHECK(velocity.x == x.velocity);
  CHECK(velocity.y == y.velocity);
}
