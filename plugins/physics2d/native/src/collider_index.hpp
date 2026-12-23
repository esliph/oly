#pragma once

#include "broadphase.hpp"
#include "collider_set.hpp"
#include "oly/physics2d/plugin.hpp"

namespace oly::physics2d {

  namespace detail {

    struct ColliderIndexState {
      ColliderSet colliders;
      UniformGrid grid;
    };

    class ColliderIndexAccess {
     public:
      static ColliderIndexState& state(ColliderIndex& index) noexcept {
        return *index.state_;
      }

      static const ColliderIndexState& state(const ColliderIndex& index) noexcept {
        return *index.state_;
      }
    };

  }

}
