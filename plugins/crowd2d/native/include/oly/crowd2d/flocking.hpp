#pragma once

#include <cmath>
#include <cstdint>

#include "oly/core/assert.hpp"
#include "oly/math/vector.hpp"

namespace oly::crowd2d {

  inline math::Vector2 separation(const math::Vector2& self, const math::Vector2& other, float reach) {
    OLY_ASSERT(reach > 0.0f, "separation: reach={:g} is not above 0", static_cast<double>(reach));

    const double offsetX = static_cast<double>(self.x) - other.x;
    const double offsetY = static_cast<double>(self.y) - other.y;
    const double distance = std::sqrt(offsetX * offsetX + offsetY * offsetY);

    if (distance == 0.0 || distance >= reach) {
      return math::Vector2{0.0f, 0.0f};
    }

    const double scale = (1.0 - distance / reach) / distance;

    return math::Vector2{static_cast<float>(offsetX * scale), static_cast<float>(offsetY * scale)};
  }

  class Flock {
   private:
    math::Vector2 position_;
    math::Vector2 velocity_;
    float separationReach_;
    math::Vector2 separationSum_{0.0f, 0.0f};
    math::Vector2 positionSum_{0.0f, 0.0f};
    math::Vector2 velocitySum_{0.0f, 0.0f};
    uint32_t count_ = 0;

   public:
    Flock(const math::Vector2& position, const math::Vector2& velocity, float separationReach)
      : position_(position),
        velocity_(velocity),
        separationReach_(separationReach) {
      OLY_ASSERT(separationReach > 0.0f, "Flock: separationReach={:g} is not above 0", static_cast<double>(separationReach));
    }

    // The agent itself counts as a neighbour when it is added: skip it.
    void add(const math::Vector2& position, const math::Vector2& velocity) {
      separationSum_ = separationSum_ + crowd2d::separation(position_, position, separationReach_);
      positionSum_ = positionSum_ + (position - position_);
      velocitySum_ = velocitySum_ + (velocity - velocity_);
      ++count_;
    }

    math::Vector2 separation() const {
      return separationSum_;
    }

    math::Vector2 alignment() const {
      return mean(velocitySum_);
    }

    math::Vector2 cohesion() const {
      return mean(positionSum_);
    }

    uint32_t count() const {
      return count_;
    }

   private:
    math::Vector2 mean(const math::Vector2& sum) const {
      if (count_ == 0) {
        return math::Vector2{0.0f, 0.0f};
      }

      const auto divisor = static_cast<float>(count_);

      return math::Vector2{sum.x / divisor, sum.y / divisor};
    }
  };

}
