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
      // Both keyed by keyOf: children by the parent, slots by the child. A slot is the position of the child in its parent's
      // list, so a child leaves in O(1).
      std::unordered_map<uint64_t, std::vector<ecs::Entity>> children;
      std::unordered_map<uint64_t, uint32_t> slots;
      std::vector<ecs::Entity> order; // every entity with a Parent, each after its own parent
      std::vector<ecs::Entity> pending; // the walk of propagateFrom, kept so a warm call allocates nothing
      bool orderDirty = true;

      static uint64_t keyOf(ecs::Entity entity) noexcept {
        return (uint64_t(entity.index) << 32) | entity.generation;
      }
    };

    void addPropagation(app::Engine& engine);
    void addRebuild(app::Engine& engine);

  }

  // It takes the World so that Hierarchy stays inside essentials2d, so a system that calls it is exclusive.
  void propagateFrom(ecs::World& world, std::span<const ecs::Entity> roots);

  // The destructor removes the observers, but that Position implies WorldTransform cannot be undone: a World that outlives its
  // Engine keeps giving Position a WorldTransform that nothing updates.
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
