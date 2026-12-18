#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "oly/app/plugin.hpp"
#include "oly/ecs/observer.hpp"
#include "oly/ecs/world.hpp"

namespace oly::essentials2d {
  // The phase of the propagation, in the fixed step, after app::Update and before app::UpdateAfter.
  struct Propagation {};

  namespace detail {
    // The state of the plugin, a World resource; the observers get its address as userData. It changes only inside observers,
    // so it is off the hot path.
    struct Hierarchy {
      // Keyed by (index << 32) | generation of the parent.
      std::unordered_map<uint64_t, std::vector<ecs::Entity>> children;
      // Position of each child in its parent's list, keyed like children by the child, so a child leaves in O(1).
      std::unordered_map<uint64_t, uint32_t> slots;
      std::vector<ecs::Entity> order; // every entity with a Parent, each after its own parent
      std::vector<ecs::Entity> pending; // the walk of propagateFrom, kept so a warm call allocates nothing
      bool orderDirty = true;

      static uint64_t keyOf(ecs::Entity entity) noexcept {
        return (uint64_t(entity.index) << 32) | entity.generation;
      }
    };

    // Registers the propagation system in the Propagation phase.
    void addPropagation(app::Engine& engine);

    // Registers the system that rebuilds the index in the RebuildDerived phase.
    void addRebuild(app::Engine& engine);
  }

  // Recomputes at once the WorldTransform of each root and of its descendants, each parent before its children. It takes the
  // World so that Hierarchy stays inside essentials2d, so a system that calls it is exclusive.
  void propagateFrom(ecs::World& world, std::span<const ecs::Entity> roots);

  // Position, Rotation and Scale are local; WorldTransform is derived from them and from the Parent chain, and the
  // plugin writes it: once per fixed step in the Propagation phase, after Update, at once when it is added, and at once for the roots given to propagateFrom. Each step
  // recomputes only what changed since the last one: the roots whose local components or WorldTransform changed, and the
  // children whose own components or whose parent's WorldTransform changed. A missing Rotation
  // is the identity and a missing Scale is 1. Re-parenting and un-parenting keep the local values. Destroying an entity
  // destroys its descendants, whichever way the destroy happens.
  //
  // Position implies WorldTransform on the World, and that cannot be undone: the destructor removes the observers but
  // the implication stays, so a World that outlives its Engine keeps giving Position a WorldTransform that nothing
  // updates.
  //
  // A Parent that points to a dead entity, to its own entity or to one of its descendants is a contract error (OLY_ASSERT).
  // So is installing the plugin on a World that already had it installed, by a live Engine or a destroyed one: it installs once per World.
  class Plugin final : public app::Plugin {
   private:
    static constexpr uint32_t ObserverCount = 4;

    ecs::World* world_ = nullptr;
    std::array<ecs::ObserverId, ObserverCount> observers_{};

   public:
    ~Plugin() override;

    void install(app::Engine& engine) override;

    // For tests: whether the children index and the HasChildren markers agree with the Parent components of the world.
    std::expected<void, std::string> checkHierarchy(ecs::World& world) const;

   private:
    static void onParentAdded(ecs::ObserverContext& context);
    static void onParentRemoved(ecs::ObserverContext& context);
    static void onWorldTransformAdded(ecs::ObserverContext& context);
    static void onHasChildrenRemoved(ecs::ObserverContext& context);
  };
}
