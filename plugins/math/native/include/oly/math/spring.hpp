#pragma once

#include <cmath>
#include <numbers>

#include "oly/core/assert.hpp"
#include "oly/math/schema.generated.hpp"

namespace oly::math {

  // The coefficients of one step of a damped spring, computed once and applied to any number of values.
  struct SpringStep {
    float valueFromValue;
    float valueFromVelocity;
    float velocityFromValue;
    float velocityFromVelocity;
  };

  // The exact solution of the spring, so it is stable for any deltaTime. `frequency` is in Hz; a `damping` of 0 never stops and one of 1
  // never passes the target from rest. Not the same bits on native and web: std::exp, std::sin and std::cos differ between their libraries.
  inline SpringStep springStep(float frequency, float damping, float deltaTime) {
    OLY_ASSERT(frequency > 0.0f, "springStep: frequency={:g} is not above 0", static_cast<double>(frequency));
    OLY_ASSERT(damping >= 0.0f && damping <= 1.0f, "springStep: damping={:g} is outside 0..1", static_cast<double>(damping));
    OLY_ASSERT(deltaTime >= 0.0f, "springStep: deltaTime={:g} is negative", static_cast<double>(deltaTime));

    const float angular = 2.0f * std::numbers::pi_v<float> * frequency;
    const float decay = damping * angular;
    const float oscillation = angular * std::sqrt(1.0f - damping * damping);

    const float envelope = std::exp(-decay * deltaTime);
    const float cosine = std::cos(oscillation * deltaTime);
    // sin(w * t) / w tends to t as w tends to 0, which is the critical damping.
    const float sine = oscillation > 0.0f ? std::sin(oscillation * deltaTime) / oscillation : deltaTime;

    return SpringStep{
      envelope * (cosine + decay * sine),
      envelope * sine,
      -envelope * angular * angular * sine,
      envelope * (cosine - decay * sine),
    };
  }

  inline void advanceSpring(const SpringStep& step, float& value, float& velocity, float target) {
    const float offset = value - target;
    const float previousVelocity = velocity;

    value = target + step.valueFromValue * offset + step.valueFromVelocity * previousVelocity;
    velocity = step.velocityFromValue * offset + step.velocityFromVelocity * previousVelocity;
  }

  inline void advanceSpring(const SpringStep& step, Vector2& value, Vector2& velocity, const Vector2& target) {
    advanceSpring(step, value.x, velocity.x, target.x);
    advanceSpring(step, value.y, velocity.y, target.y);
  }

}
