#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

#include "oly/core/assert.hpp"
#include "oly/math/schema.generated.hpp"

namespace oly::math {

  // With amount 1 the result may differ from `to` in the last bit.
  inline float mix(float from, float to, float amount) {
    return from + (to - from) * amount;
  }

  inline Vector2 mix(const Vector2& from, const Vector2& to, float amount) {
    return Vector2{mix(from.x, to.x, amount), mix(from.y, to.y, amount)};
  }

  inline Vector3 mix(const Vector3& from, const Vector3& to, float amount) {
    return Vector3{mix(from.x, to.x, amount), mix(from.y, to.y, amount), mix(from.z, to.z, amount)};
  }

  inline float saturate(float value) {
    return std::clamp(value, 0.0f, 1.0f);
  }

  // Never passes the target, and arrives with its exact bits.
  inline float moveTowards(float from, float target, float maxDistance) {
    OLY_ASSERT(maxDistance >= 0.0f, "moveTowards: maxDistance={:g} is negative", static_cast<double>(maxDistance));

    const float remaining = target - from;

    if (std::fabs(remaining) <= maxDistance) {
      return target;
    }

    return from + std::copysign(maxDistance, remaining);
  }

  // From `low` inclusive to `high` exclusive.
  inline float wrap(float value, float low, float high) {
    OLY_ASSERT(low < high, "wrap: low={:g} is not under high={:g}", static_cast<double>(low), static_cast<double>(high));

    const float span = high - low;
    float offset = std::fmod(value - low, span);

    if (offset < 0.0f) {
      offset += span;
    }

    const float wrapped = low + offset;

    // The sums above may round up to high, which is outside the range.
    return wrapped < high ? wrapped : low;
  }

  // The inverse of mix, not clamped.
  inline float fraction(float low, float high, float value) {
    OLY_ASSERT(low != high, "fraction: low and high are both {:g}", static_cast<double>(low));

    return (value - low) / (high - low);
  }

  inline float remap(float value, float fromLow, float fromHigh, float toLow, float toHigh) {
    OLY_ASSERT(fromLow != fromHigh, "remap: fromLow and fromHigh are both {:g}", static_cast<double>(fromLow));

    return mix(toLow, toHigh, fraction(fromLow, fromHigh, value));
  }

  inline float smoothstep(float low, float high, float value) {
    OLY_ASSERT(low != high, "smoothstep: low and high are both {:g}", static_cast<double>(low));

    const float amount = saturate((value - low) / (high - low));

    return amount * amount * (3.0f - 2.0f * amount);
  }

  // Not the same bits on native and web: std::exp differs between their libraries.
  inline float approach(float rate, float deltaTime) {
    OLY_ASSERT(rate >= 0.0f, "approach: rate={:g} is negative", static_cast<double>(rate));
    OLY_ASSERT(deltaTime >= 0.0f, "approach: deltaTime={:g} is negative", static_cast<double>(deltaTime));

    return 1.0f - std::exp(-rate * deltaTime);
  }

  inline float wrapAngle(float angle) {
    // std::remainder is exact, so every platform gives the same bits.
    return std::remainder(angle, 2.0f * std::numbers::pi_v<float>);
  }

  // The result is not wrapped, so an angle interpolated between two steps never jumps.
  inline float turnTowards(float angle, float target, float maxTurn) {
    OLY_ASSERT(maxTurn >= 0.0f, "turnTowards: maxTurn={:g} is negative", static_cast<double>(maxTurn));

    const float shortestTurn = wrapAngle(target - angle);

    return angle + std::clamp(shortestTurn, -maxTurn, maxTurn);
  }

}
