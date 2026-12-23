#pragma once

#include <concepts>
#include <string_view>

namespace oly::core {

  // Specialized by generated code: static constexpr std::string_view qualifiedName.
  template <class T>
  struct Identity;

  template <class T>
  concept HasIdentity = requires {
    { Identity<T>::qualifiedName } -> std::convertible_to<std::string_view>;
  };

}
