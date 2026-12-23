#pragma once

#include <cstdint>

#include "oly/core/assert.hpp"
#include "oly/math/schema.generated.hpp"

namespace oly::math {

  namespace detail {

    inline constexpr uint64_t GoldenGamma = 0x9e3779b97f4a7c15ull;

    // One SplitMix64 step from `key`: the gamma is added first, so key 0 does not give 0.
    inline uint64_t scramble(uint64_t key) {
      uint64_t bits = key + GoldenGamma;

      bits = (bits ^ (bits >> 30)) * 0xbf58476d1ce4e5b9ull;
      bits = (bits ^ (bits >> 27)) * 0x94d049bb133111ebull;

      return bits ^ (bits >> 31);
    }

    // The high 24 bits, which a float holds exactly, so the result never rounds up to 1.
    inline float unitOf(uint64_t bits) {
      return static_cast<float>(bits >> 40) * 0x1p-24f;
    }

  }

  inline uint64_t nextBits(Random& random) {
    const uint64_t bits = detail::scramble(random.state);

    random.state += detail::GoldenGamma;

    return bits;
  }

  inline float unit(Random& random) {
    return detail::unitOf(nextBits(random));
  }

  // Rounding may give `high`.
  inline float between(Random& random, float low, float high) {
    return low + (high - low) * unit(random);
  }

  inline Vector2 between(Random& random, const Vector2& low, const Vector2& high) {
    // Two statements: the order of the draws inside one call is up to the compiler.
    const float x = between(random, low.x, high.x);
    const float y = between(random, low.y, high.y);

    return Vector2{x, y};
  }

  // A probability of 0 never happens and one of 1 always does.
  inline bool chance(Random& random, float probability) {
    return unit(random) < probability;
  }

  // The bias is at most count / 2^32.
  inline uint32_t below(Random& random, uint32_t count) {
    OLY_ASSERT(count > 0, "below: count is 0");

    const uint64_t highBits = nextBits(random) >> 32;

    return static_cast<uint32_t>((highBits * count) >> 32);
  }

}
