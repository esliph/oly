#pragma once

#include <cmath>
#include <concepts>

#include "oly/core/assert.hpp"
#include "oly/math/schema.generated.hpp"

namespace oly::math {

  namespace detail {

    // A type with a z is refused, so a 3D position does not lose it in silence.
    template <class T>
    concept PlanarPoint = std::same_as<decltype(T::x), float> && std::same_as<decltype(T::y), float> && !requires(const T& value) { value.z; };

    // In float the squares of a very small or very large vector underflow or overflow.
    inline double preciseLength(const Vector2& vector) {
      const double x = vector.x;
      const double y = vector.y;

      return std::sqrt(x * x + y * y);
    }

    inline double preciseLength(const Vector3& vector) {
      const double x = vector.x;
      const double y = vector.y;
      const double z = vector.z;

      return std::sqrt(x * x + y * y + z * z);
    }

    inline Vector2 divided(const Vector2& vector, double divisor) {
      return Vector2{static_cast<float>(vector.x / divisor), static_cast<float>(vector.y / divisor)};
    }

  }

  template <detail::PlanarPoint T>
  Vector2 vectorOf(const T& value) {
    return Vector2{value.x, value.y};
  }

  inline Vector2 operator+(const Vector2& left, const Vector2& right) {
    return Vector2{left.x + right.x, left.y + right.y};
  }

  inline Vector2 operator-(const Vector2& left, const Vector2& right) {
    return Vector2{left.x - right.x, left.y - right.y};
  }

  inline Vector2 operator*(const Vector2& vector, float factor) {
    return Vector2{vector.x * factor, vector.y * factor};
  }

  inline float dot(const Vector2& left, const Vector2& right) {
    return left.x * right.x + left.y * right.y;
  }

  inline float length(const Vector2& vector) {
    return static_cast<float>(detail::preciseLength(vector));
  }

  inline float distanceSquared(const Vector2& from, const Vector2& to) {
    const Vector2 offset = to - from;

    return dot(offset, offset);
  }

  inline float distance(const Vector2& from, const Vector2& to) {
    return length(to - from);
  }

  inline Vector2 moveTowards(const Vector2& from, const Vector2& target, float maxDistance) {
    OLY_ASSERT(maxDistance >= 0.0f, "moveTowards: maxDistance={:g} is negative", static_cast<double>(maxDistance));

    const Vector2 offset = target - from;
    const double remaining = detail::preciseLength(offset);

    if (remaining <= maxDistance) {
      return target;
    }

    return from + offset * static_cast<float>(maxDistance / remaining);
  }

  inline Vector2 perpendicular(const Vector2& vector) {
    return Vector2{-vector.y, vector.x};
  }

  inline Vector2 normalize(const Vector2& vector) {
    const double divisor = detail::preciseLength(vector);

    OLY_ASSERT(divisor != 0.0, "normalize: math::Vector2 has length 0");

    return detail::divided(vector, divisor);
  }

  inline Vector2 normalizeOr(const Vector2& vector, const Vector2& fallback) {
    const double divisor = detail::preciseLength(vector);

    if (divisor == 0.0) {
      return fallback;
    }

    return detail::divided(vector, divisor);
  }

  inline Vector3 operator+(const Vector3& left, const Vector3& right) {
    return Vector3{left.x + right.x, left.y + right.y, left.z + right.z};
  }

  inline Vector3 operator-(const Vector3& left, const Vector3& right) {
    return Vector3{left.x - right.x, left.y - right.y, left.z - right.z};
  }

  inline Vector3 operator*(const Vector3& vector, float factor) {
    return Vector3{vector.x * factor, vector.y * factor, vector.z * factor};
  }

  inline float dot(const Vector3& left, const Vector3& right) {
    return left.x * right.x + left.y * right.y + left.z * right.z;
  }

  // Right-handed: the cross of the x and y axes is the z axis.
  inline Vector3 cross(const Vector3& left, const Vector3& right) {
    return Vector3{left.y * right.z - left.z * right.y, left.z * right.x - left.x * right.z, left.x * right.y - left.y * right.x};
  }

  inline float length(const Vector3& vector) {
    return static_cast<float>(detail::preciseLength(vector));
  }

  inline Vector3 normalize(const Vector3& vector) {
    const double divisor = detail::preciseLength(vector);

    OLY_ASSERT(divisor != 0.0, "normalize: math::Vector3 has length 0");

    return Vector3{static_cast<float>(vector.x / divisor), static_cast<float>(vector.y / divisor), static_cast<float>(vector.z / divisor)};
  }

  // rotate, directionOf and angleOf do not give the same bits on native and web: their math libraries differ.
  inline Vector2 rotate(const Vector2& vector, float angle) {
    const float cosine = std::cos(angle);
    const float sine = std::sin(angle);

    return Vector2{vector.x * cosine - vector.y * sine, vector.x * sine + vector.y * cosine};
  }

  inline Vector2 directionOf(float angle) {
    return Vector2{std::cos(angle), std::sin(angle)};
  }

  inline float angleOf(const Vector2& vector) {
    return std::atan2(vector.y, vector.x);
  }

}
