#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "oly/math/curves.hpp"
#include "oly/math/hash.hpp"
#include "oly/math/schema.generated.hpp"

namespace oly::camera2d {

  // A frame resource of the Engine, so a menu on the frame side can write it.
  struct FrameSettings {
    float shakeDistance = 12.0f;
    float shakeScale = 1.0f;
  };

  // Smooth noise in -1..1. The end of a cell is the start of the next one, so it has no jump.
  inline float shakeNoise(double time, uint64_t axis) {
    constexpr double ShakeFrequency = 15.0;

    const double position = time * ShakeFrequency;
    const double cell = std::floor(position);
    const uint64_t key = static_cast<uint64_t>(cell) * 2 + axis;
    const float amount = math::smoothstep(0.0f, 1.0f, static_cast<float>(position - cell));

    return math::mix(math::hashUnit(key), math::hashUnit(key + 2), amount) * 2.0f - 1.0f;
  }

  // In world units: at most trauma² · shakeDistance · shakeScale / zoom on each axis, with the trauma limited to 0..1.
  inline math::Vector2 shakeOffset(float trauma, float zoom, double time, const FrameSettings& settings) {
    const float limited = std::clamp(trauma, 0.0f, 1.0f);
    const float amplitude = limited * limited * settings.shakeDistance * settings.shakeScale / zoom;

    return math::Vector2{shakeNoise(time, 0) * amplitude, shakeNoise(time, 1) * amplitude};
  }

}
