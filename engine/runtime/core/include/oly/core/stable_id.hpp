#pragma once

#include <cstdint>
#include <string_view>

namespace oly::core {

  using StableId = uint64_t;

  inline constexpr StableId NoStableId = 0;

  // 64-bit FNV-1a of the bytes. The same name gives the same id in every build, compiler and environment.
  constexpr StableId stableIdOf(std::string_view qualifiedName) noexcept {
    constexpr StableId offsetBasis = 0xcbf29ce484222325ULL;
    constexpr StableId prime = 0x100000001b3ULL;

    StableId hash = offsetBasis;

    for (const char character : qualifiedName) {
      hash ^= static_cast<unsigned char>(character);
      hash *= prime;
    }

    return hash;
  }

}
