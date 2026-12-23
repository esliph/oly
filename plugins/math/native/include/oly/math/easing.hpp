#pragma once

#include "oly/math/curves.hpp"

namespace oly::math {

  // Every curve clamps `amount` to 0..1: a timer usually ends a little past its duration.

  inline float easeInQuadratic(float amount) {
    const float position = saturate(amount);

    return position * position;
  }

  inline float easeOutQuadratic(float amount) {
    return 1.0f - easeInQuadratic(1.0f - amount);
  }

  inline float easeInCubic(float amount) {
    const float position = saturate(amount);

    return position * position * position;
  }

  inline float easeOutCubic(float amount) {
    return 1.0f - easeInCubic(1.0f - amount);
  }

  inline float easeOutBack(float amount) {
    // Penner's constant: the curve passes the end by 10%.
    constexpr float Overshoot = 1.70158f;

    const float remaining = 1.0f - saturate(amount);

    return 1.0f - remaining * remaining * ((Overshoot + 1.0f) * remaining - Overshoot);
  }

  inline float easeOutBounce(float amount) {
    // Four arcs of parabolas over 0..2.75, the first from 0 and each of the others around its lowest point.
    const float position = saturate(amount) * 2.75f;

    const auto arc = [position](float center, float height) {
      const float offset = position - center;

      return offset * offset + height;
    };

    if (position < 1.0f) {
      return arc(0.0f, 0.0f);
    }

    if (position < 2.0f) {
      return arc(1.5f, 0.75f);
    }

    if (position < 2.5f) {
      return arc(2.25f, 0.9375f);
    }

    return arc(2.625f, 0.984375f);
  }

}
