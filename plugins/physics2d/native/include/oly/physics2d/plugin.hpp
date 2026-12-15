#pragma once

#include <span>
#include <vector>

#include "oly/app/plugin.hpp"
#include "oly/ecs/entity.hpp"

namespace oly::physics2d {
  // The phase of the physics, in the fixed step, after app::Update and before essentials2d::Propagation.
  struct Physics {};

  // The phase of the contact detection, in the fixed step, after essentials2d::Propagation and before app::UpdateAfter.
  struct Collision {};

  inline constexpr float DefaultCellSize = 32.0f;

  struct ContactPair {
    ecs::Entity first;
    ecs::Entity second;

    friend bool operator==(const ContactPair&, const ContactPair&) = default;
  };

  namespace detail {
    class ContactsAccess;
  }

  class Contacts {
   private:
    friend class detail::ContactsAccess;

    std::vector<ContactPair> pairs_;

   public:
    // Sorted by (first, second) entity key. Complete from app::UpdateAfter on; a system in app::Update sees the previous step's.
    std::span<const ContactPair> pairs() const noexcept;
    // Either order of the two entities. Binary search.
    bool touching(ecs::Entity first, ecs::Entity second) const noexcept;
  };

  // Declares the Physics phase and its system: Position += Body velocity * the fixed step, for every entity with both.
  // Also declares the Collision phase, the ColliderSettings and Contacts resources.
  class Plugin final : public app::Plugin {
   public:
    void install(app::Engine& engine) override;
  };
}
