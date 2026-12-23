#include "oly/core/reflection.hpp"

namespace oly::core {

  const TypeDescriptor* findTypeDescriptor(std::span<const TypeDescriptor> table, StableId stableId) noexcept {
    for (const TypeDescriptor& descriptor : table) {
      if (descriptor.stableId == stableId) {
        return &descriptor;
      }
    }

    return nullptr;
  }

}
