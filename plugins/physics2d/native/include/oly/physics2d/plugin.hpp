#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "oly/app/plugin.hpp"
#include "oly/ecs/entity.hpp"
#include "oly/shapes2d/schema.generated.hpp"

namespace oly::physics2d {
  // The phase of the physics, in the fixed step, after app::Update and before essentials2d::Propagation.
  struct Physics {};

  // The phase of the contact detection, in the fixed step, after essentials2d::Propagation and before app::UpdateAfter.
  struct Collision {};

  inline constexpr float DefaultCellSize = 32.0f;
  inline constexpr float DefaultPenetrationSlop = 0.01f;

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
    // Sorted by (first, second) entity key. A save holds them. Complete from app::UpdateAfter on; a system in app::Update sees the previous step's.
    std::span<const ContactPair> pairs() const noexcept;
    // Either order of the two entities. Binary search.
    bool touching(ecs::Entity first, ecs::Entity second) const noexcept;
  };

  struct RaycastHit {
    ecs::Entity entity;
    float distance;
    float normalX;
    float normalY;
  };

  namespace detail {
    struct ColliderIndexState;
    class ColliderIndexAccess;
  }

  // A collider is seen when (collider.layer & mask) != 0. overlapping and containing append to out and never clear it. The
  // answers hold the colliders as of the last Collision, destroyed entities included; before any, those that exist when
  // RebuildDerived runs, in the first frame before the root machines start. Raycast hits at the same distance resolve to the
  // lower entity key.
  class ColliderIndex {
   private:
    friend class detail::ColliderIndexAccess;

    std::unique_ptr<detail::ColliderIndexState> state_;

   public:
    ColliderIndex();
    ColliderIndex(ColliderIndex&&) noexcept;
    ColliderIndex& operator=(ColliderIndex&&) noexcept;
    ~ColliderIndex();

    std::optional<RaycastHit> raycast(const shapes2d::Ray& ray, float maxDistance, uint32_t mask) const;
    void overlapping(const shapes2d::WorldCircle& shape, uint32_t mask, std::vector<ecs::Entity>& out) const;
    void overlapping(const shapes2d::Aabb& shape, uint32_t mask, std::vector<ecs::Entity>& out) const;
    void overlapping(const shapes2d::Obb& shape, uint32_t mask, std::vector<ecs::Entity>& out) const;
    void overlapping(const shapes2d::WorldCapsule& shape, uint32_t mask, std::vector<ecs::Entity>& out) const;
    void containing(float x, float y, uint32_t mask, std::vector<ecs::Entity>& out) const;
  };

  // Declares the Physics phase and its system: Position += Body velocity * the fixed step, for every entity with both.
  // Also declares the Collision phase, the ColliderSettings, Contacts and ColliderIndex resources.
  class Plugin final : public app::Plugin {
   public:
    void install(app::Engine& engine) override;
  };
}
