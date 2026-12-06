#include <span>

#include "compose.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/essentials3d/plugin.hpp"

namespace oly::essentials3d {
  namespace {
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

    // A child is recomputed when anything it is composed from changed since the last run: its own locals or `Parent`, its
    // `WorldTransform` (a foreign write), or its parent's `WorldTransform`. A parent without one leaves no tick to read, so
    // that child is recomputed every run.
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
      // Visiting a mutable row is what marks it, so these empty passes carry a local change into the tick of `WorldTransform`
      // that the three passes below filter on. The Position pass resets the angle and the scale, so a root whose Position
      // alone changed has to run all three.
      touchedPositions.each([](WorldTransform&) {});
      touchedRotations.each([](WorldTransform&) {});
      touchedScales.each([](WorldTransform&) {});

      positions.each([](const Position& position, WorldTransform& world) {
        world = WorldTransform{position.x, position.y, position.z, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f};
      });
      rotations.each([](const Rotation& rotation, WorldTransform& world) {
        world.rotationX = rotation.x;
        world.rotationY = rotation.y;
        world.rotationZ = rotation.z;
        world.rotationW = rotation.w;
      });
      scales.each([](const Scale& scale, WorldTransform& world) {
        world.scaleX = scale.x;
        world.scaleY = scale.y;
        world.scaleZ = scale.z;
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

        worlds.get(child) = compose(parentWorld != nullptr ? *parentWorld : IdentityWorld, *position, rotation != nullptr ? *rotation : IdentityRotation,
                                    scale != nullptr ? *scale : UnitScale);
      }
    }
  }

  void detail::addPropagation(app::Engine& engine) {
    engine.addSystem<&propagateTransforms>(Propagation{}, "propagateTransforms");
  }
}
