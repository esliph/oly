#include <algorithm>
#include <string_view>
#include <utility>

#include "compose.hpp"
#include "oly/app/engine.hpp"
#include "oly/core/assert.hpp"
#include "oly/core/type_name.hpp"
#include "oly/essentials2d/plugin.hpp"

namespace oly::essentials2d {

  namespace {

    // A parent without a WorldTransform (a group with no Position) counts as the identity.
    void computeWorldTransform(ecs::World& world, ecs::Entity entity) {
      const Position* position = world.tryGet<const Position>(entity);
      WorldTransform* destination = world.tryGet<WorldTransform>(entity);

      if (position == nullptr || destination == nullptr) {
        return;
      }

      const Rotation* rotation = world.tryGet<const Rotation>(entity);
      const Scale* scale = world.tryGet<const Scale>(entity);
      const Parent* parent = world.tryGet<const Parent>(entity);
      const WorldTransform* parentWorld = parent != nullptr ? world.tryGet<const WorldTransform>(parent->entity) : nullptr;

      const WorldTransform& parentTransform = parentWorld != nullptr ? *parentWorld : IdentityWorld;
      const float angle = rotation != nullptr ? rotation->angle : 0.0f;
      const float scaleX = scale != nullptr ? scale->x : 1.0f;
      const float scaleY = scale != nullptr ? scale->y : 1.0f;

      *destination = compose(parentTransform, *position, angle, scaleX, scaleY);
    }

    // Only the asserts call it.
    [[maybe_unused]] bool isSelfOrAncestor(ecs::World& world, ecs::Entity candidate, ecs::Entity from) {
      for (ecs::Entity current = from;;) {
        if (current == candidate) {
          return true;
        }

        const Parent* parent = world.tryGet<const Parent>(current);

        if (parent == nullptr) {
          return false;
        }

        current = parent->entity;
      }
    }

  }

  void Plugin::onParentAdded(ecs::ObserverContext& context) {
    detail::Hierarchy& hierarchy = *static_cast<detail::Hierarchy*>(context.userData());
    ecs::World& world = context.world();

    const ecs::Entity entity = context.entity();
    const ecs::Entity parent = world.get<const Parent>(entity).entity;

    [[maybe_unused]] constexpr std::string_view typeName = core::typeName<Parent>();

    OLY_ASSERT(world.isAlive(parent), "add e={}:{} type={}: parent e={}:{} is dead", entity.index, entity.generation, typeName, parent.index, parent.generation);
    OLY_ASSERT(parent != entity, "add e={}:{} type={}: an entity cannot be its own parent", entity.index, entity.generation, typeName);
    OLY_ASSERT(!isSelfOrAncestor(world, entity, parent), "add e={}:{} type={}: parent e={}:{} is a descendant of the entity", entity.index,
               entity.generation, typeName, parent.index, parent.generation);

    std::vector<ecs::Entity>& siblings = hierarchy.children[detail::Hierarchy::keyOf(parent)];
    const bool firstChild = siblings.empty();

    hierarchy.slots[detail::Hierarchy::keyOf(entity)] = static_cast<uint32_t>(siblings.size());
    siblings.push_back(entity);

    if (firstChild) {
      context.commands().add(parent, HasChildren{});
    }

    hierarchy.orderDirty = true;

    computeWorldTransform(world, entity);
  }

  void Plugin::onParentRemoved(ecs::ObserverContext& context) {
    detail::Hierarchy& hierarchy = *static_cast<detail::Hierarchy*>(context.userData());
    ecs::World& world = context.world();

    const ecs::Entity entity = context.entity();
    const ecs::Entity parent = world.get<const Parent>(entity).entity;

    hierarchy.orderDirty = true;

    const auto slot = hierarchy.slots.find(detail::Hierarchy::keyOf(entity));
    const auto found = hierarchy.children.find(detail::Hierarchy::keyOf(parent));

    const bool isMissingFromIndex = found == hierarchy.children.end() || slot == hierarchy.slots.end() || slot->second >= found->second.size() || found->second[slot->second] != entity;

    // A parent already erased by the cascade, or a Parent written through get (a contract violation), leaves nothing to fix.
    if (isMissingFromIndex) {
      if (slot != hierarchy.slots.end() && found == hierarchy.children.end()) {
        hierarchy.slots.erase(slot);
      }

      return;
    }

    std::vector<ecs::Entity>& siblings = found->second;
    const uint32_t index = slot->second;
    const ecs::Entity moved = siblings.back();

    siblings[index] = moved;
    hierarchy.slots[detail::Hierarchy::keyOf(moved)] = index;

    siblings.pop_back();
    hierarchy.slots.erase(detail::Hierarchy::keyOf(entity));

    if (siblings.empty()) {
      hierarchy.children.erase(found);

      if (world.isAlive(parent)) {
        context.commands().remove<HasChildren>(parent);
      }
    }
  }

  void Plugin::onWorldTransformAdded(ecs::ObserverContext& context) {
    computeWorldTransform(context.world(), context.entity());
  }

  // The marker leaves either because the last child left (the entry is already gone) or because the parent is being
  // destroyed (children still listed).
  void Plugin::onHasChildrenRemoved(ecs::ObserverContext& context) {
    detail::Hierarchy& hierarchy = *static_cast<detail::Hierarchy*>(context.userData());
    const auto found = hierarchy.children.find(detail::Hierarchy::keyOf(context.entity()));

    if (found == hierarchy.children.end()) {
      return;
    }

    std::vector<ecs::Entity> children = std::move(found->second);

    hierarchy.children.erase(found);

    // Ascending index, so a restored World, whose list is rebuilt without the order of adding, frees the same slots as one that never saved.
    std::sort(children.begin(), children.end(), [](ecs::Entity left, ecs::Entity right) static { return left.index < right.index; });

    for (const ecs::Entity child : children) {
      context.commands().destroy(child);
    }

    hierarchy.orderDirty = true;
  }

}
