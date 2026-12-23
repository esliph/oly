#include <span>

#include "compose.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/core/assert.hpp"
#include "oly/essentials2d/plugin.hpp"

namespace oly::essentials2d {

  namespace {

    WorldTransform composeLocals(const WorldTransform* parentWorld, const Position& position, const Rotation* rotation, const Scale* scale) {
      const WorldTransform& parentTransform = parentWorld != nullptr ? *parentWorld : IdentityWorld;
      const float angle = rotation != nullptr ? rotation->angle : 0.0f;
      const float scaleX = scale != nullptr ? scale->x : 1.0f;
      const float scaleY = scale != nullptr ? scale->y : 1.0f;

      return compose(parentTransform, position, angle, scaleX, scaleY);
    }

    // Written field by field, as the three root passes of propagateTransforms do, so the result is bitwise equal to theirs.
    WorldTransform rootFromLocals(const Position& position, const Rotation* rotation, const Scale* scale) {
      const float angle = rotation != nullptr ? rotation->angle : 0.0f;
      const float scaleX = scale != nullptr ? scale->x : 1.0f;
      const float scaleY = scale != nullptr ? scale->y : 1.0f;

      return WorldTransform{position.x, position.y, angle, scaleX, scaleY};
    }

    // Breadth-first from the parents that are roots themselves, so a parent always precedes its children.
    void rebuildOrder(detail::Hierarchy& hierarchy, app::Lookup<const Parent> parents) {
      hierarchy.order.clear();

      for (const auto& [key, children] : hierarchy.children) {
        const ecs::Entity parent{static_cast<uint32_t>(key >> 32), static_cast<uint32_t>(key)};

        if (!parents.has(parent)) {
          hierarchy.order.insert(hierarchy.order.end(), children.begin(), children.end());
        }
      }

      for (size_t next = 0; next < hierarchy.order.size(); ++next) {
        const auto found = hierarchy.children.find(detail::Hierarchy::keyOf(hierarchy.order[next]));

        if (found != hierarchy.children.end()) {
          hierarchy.order.insert(hierarchy.order.end(), found->second.begin(), found->second.end());
        }
      }

      hierarchy.orderDirty = false;
    }

    // A parent without a `WorldTransform` leaves no tick to read, so its child is recomputed every run. A change of the
    // child's own `WorldTransform` is a foreign write.
    bool needsRecompute(ecs::Entity child, ecs::Entity parent, const WorldTransform* parentWorld, const app::Lookup<const WorldTransform>& worlds, const app::Lookup<const Position>& localPositions, const app::Lookup<const Rotation>& localRotations, const app::Lookup<const Scale>& localScales, const app::Lookup<const Parent>& parents) {
      return parentWorld == nullptr || worlds.changed(parent) || worlds.changed(child) || localPositions.changed(child) || parents.changed(child) || (localRotations.has(child) && localRotations.changed(child)) || (localScales.has(child) && localScales.changed(child));
    }

    void propagateTransforms(
      app::Query<WorldTransform, ecs::Without<Parent>, ecs::Changed<Position>> touchedPositions,
      app::Query<WorldTransform, ecs::Without<Parent>, ecs::Changed<Rotation>> touchedRotations,
      app::Query<WorldTransform, ecs::Without<Parent>, ecs::Changed<Scale>> touchedScales,
      app::Query<const Position, WorldTransform, ecs::Without<Parent>, ecs::Changed<WorldTransform>> positions,
      app::Query<const Rotation, WorldTransform, ecs::Without<Parent>, ecs::Changed<WorldTransform>> rotations,
      app::Query<const Scale, WorldTransform, ecs::Without<Parent>, ecs::Changed<WorldTransform>> scales,
      app::Res<detail::Hierarchy> hierarchy,
      app::Lookup<WorldTransform> worlds,
      app::Lookup<const WorldTransform> parentWorlds,
      app::Lookup<const Position> localPositions,
      app::Lookup<const Rotation> localRotations,
      app::Lookup<const Scale> localScales,
      app::Lookup<const Parent> parents) {
      // Visiting a mutable row marks it: these empty passes carry a local change into the tick the passes below filter on. The
      // Position pass resets the angle and the scale, so a root whose Position alone changed has to run all three.
      touchedPositions.each([](WorldTransform&) {});
      touchedRotations.each([](WorldTransform&) {});
      touchedScales.each([](WorldTransform&) {});

      positions.each([](const Position& position, WorldTransform& world) {
        world = WorldTransform{position.x, position.y, 0.0f, 1.0f, 1.0f};
      });

      rotations.each([](const Rotation& rotation, WorldTransform& world) {
        world.angle = rotation.angle;
      });

      scales.each([](const Scale& scale, WorldTransform& world) {
        world.scaleX = scale.x;
        world.scaleY = scale.y;
      });

      if (hierarchy->orderDirty) {
        rebuildOrder(*hierarchy, parents);
      }

      for (const ecs::Entity child : hierarchy->order) {
        const Position* position = localPositions.tryGet(child);

        if (!parentWorlds.has(child) || position == nullptr) {
          continue;
        }

        const ecs::Entity parent = parents.get(child).entity;
        const WorldTransform* parentWorld = parentWorlds.tryGet(parent);

        if (!needsRecompute(child, parent, parentWorld, parentWorlds, localPositions, localRotations, localScales, parents)) {
          continue;
        }

        const Rotation* rotation = localRotations.tryGet(child);
        const Scale* scale = localScales.tryGet(child);

        worlds.get(child) = composeLocals(parentWorld, *position, rotation, scale);
      }
    }

  }

  void propagateFrom(ecs::World& world, std::span<const ecs::Entity> roots) {
    detail::Hierarchy& hierarchy = world.resource<detail::Hierarchy>();

    hierarchy.pending.clear();

    for (const ecs::Entity root : roots) {
      OLY_ASSERT(world.isAlive(root), "propagateFrom e={}:{}: the root is dead", root.index, root.generation);
      OLY_ASSERT(!world.has<Parent>(root), "propagateFrom e={}:{}: the entity has a Parent, so it is not a root", root.index, root.generation);

      const Position* position = world.tryGet<const Position>(root);

      if (position != nullptr && world.has<WorldTransform>(root)) {
        world.get<WorldTransform>(root) = rootFromLocals(*position, world.tryGet<const Rotation>(root), world.tryGet<const Scale>(root));
      }

      hierarchy.pending.push_back(root);
    }

    for (size_t next = 0; next < hierarchy.pending.size(); ++next) {
      const ecs::Entity parent = hierarchy.pending[next];

      if (!world.has<HasChildren>(parent)) {
        continue;
      }

      const auto found = hierarchy.children.find(detail::Hierarchy::keyOf(parent));

      if (found == hierarchy.children.end()) {
        continue;
      }

      const WorldTransform* parentWorld = world.tryGet<const WorldTransform>(parent);

      for (const ecs::Entity child : found->second) {
        const Position* position = world.tryGet<const Position>(child);

        if (position != nullptr && world.has<WorldTransform>(child)) {
          const WorldTransform composed = composeLocals(parentWorld, *position, world.tryGet<const Rotation>(child), world.tryGet<const Scale>(child));

          world.get<WorldTransform>(child) = composed;
        }

        hierarchy.pending.push_back(child);
      }
    }
  }

  void detail::addPropagation(app::Engine& engine) {
    engine.addSystem<&propagateTransforms>(Propagation{}, "propagateTransforms");
  }

}
