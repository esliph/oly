#pragma once

#include <cmath>
#include <optional>

#include "oly/core/assert.hpp"
#include "oly/math/schema.generated.hpp"

namespace oly::math {

  // Seconds until a projectile fired now meets a target of constant velocity, or nullopt when it never does.
  // `offset` is the target minus the shooter.
  inline std::optional<float> interceptTime(const Vector2& offset, const Vector2& targetVelocity, float projectileSpeed) {
    OLY_ASSERT(projectileSpeed > 0.0f, "interceptTime: projectileSpeed={:g} is not above 0", static_cast<double>(projectileSpeed));

    // In double the squares of any float stay in range.
    const double offsetX = offset.x;
    const double offsetY = offset.y;
    const double velocityX = targetVelocity.x;
    const double velocityY = targetVelocity.y;
    const double speed = projectileSpeed;

    // |offset + targetVelocity * t| = projectileSpeed * t, squared: quadratic * t^2 + 2 * halfLinear * t + constant = 0.
    const double quadratic = velocityX * velocityX + velocityY * velocityY - speed * speed;
    const double halfLinear = offsetX * velocityX + offsetY * velocityY;
    const double constant = offsetX * offsetX + offsetY * offsetY;
    const double discriminant = halfLinear * halfLinear - quadratic * constant;

    if (constant == 0.0) {
      return 0.0f;
    }

    if (discriminant < 0.0) {
      return std::nullopt;
    }

    const double root = std::sqrt(discriminant);

    // Each branch adds two terms of the same sign, so nothing cancels, and quadratic == 0 needs no case.
    if (halfLinear > 0.0) {
      return quadratic < 0.0 ? std::optional<float>(static_cast<float>((halfLinear + root) / -quadratic)) : std::nullopt;
    }

    const double divisor = root - halfLinear;

    return divisor > 0.0 ? std::optional<float>(static_cast<float>(constant / divisor)) : std::nullopt;
  }

}
