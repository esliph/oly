#pragma once

#include <cstdint>
#include <string_view>

#include "oly/core/identity.hpp"

struct CapiTestEvent {
  uint32_t value;
  float amount;
};

// Not in the test registry: used to prove that a handler of another type is rejected.
struct CapiOtherEvent {
  uint32_t value;
};

// A component of the schema, with the identity the generated code would give it.
struct CapiIdentified {
  uint64_t value;
};

namespace oly::core {

  template <>
  struct Identity<CapiIdentified> {
    static constexpr std::string_view qualifiedName = "capitest::CapiIdentified";
  };

}
