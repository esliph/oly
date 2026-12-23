#include "oly/physics2d/plugin.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "collider_index.hpp"
#include "collider_set.hpp"
#include "detection.hpp"
#include "narrowphase.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/core/type_name.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/physics2d/schema.generated.hpp"
#include "oly/shapes2d/geometry.hpp"
#include "response.hpp"

namespace oly::physics2d {

  namespace {

    template <class Shape>
    struct GatheredCollider {
      ecs::Entity entity;
      Collider collider;
      Shape shape;
      shapes2d::Aabb bounds;
    };

    using CircleColliders = app::Query<const essentials2d::WorldTransform, const Collider, const shapes2d::CircleShape>;
    using BoxColliders = app::Query<const essentials2d::WorldTransform, const Collider, const shapes2d::BoxShape>;
    using CapsuleColliders = app::Query<const essentials2d::WorldTransform, const Collider, const shapes2d::CapsuleShape>;

    shapes2d::Circle shapeOf(const shapes2d::CircleShape& component) {
      return component.circle;
    }

    shapes2d::Box shapeOf(const shapes2d::BoxShape& component) {
      return component.box;
    }

    shapes2d::Capsule shapeOf(const shapes2d::CapsuleShape& component) {
      return component.capsule;
    }

    void integrate(app::Query<essentials2d::Position, const Body> bodies, const app::StepInfo& step) {
      const float deltaTime = step.fixedDeltaTime;

      bodies.each([deltaTime](essentials2d::Position& position, const Body& body) {
        position.x += body.velocityX * deltaTime;
        position.y += body.velocityY * deltaTime;
      });
    }

    // matchedCount counts archetypes, and an archetype that lost its last entity stays matched, so only a visited row is an offender.
    template <class InvalidQuery>
    void rejectInvalidColliders(InvalidQuery& invalid) {
      ecs::Entity offender = ecs::NullEntity;

      invalid.each([&offender](ecs::Entity entity, const Collider&) {
        offender = offender == ecs::NullEntity ? entity : offender;
      });

      if (offender == ecs::NullEntity) {
        return;
      }

      [[maybe_unused]] constexpr std::string_view typeName = core::typeName<Collider>();

      OLY_ASSERT(false, "detectContacts e={}:{} type={}: needs exactly one of CircleShape, BoxShape, CapsuleShape", offender.index, offender.generation, typeName);
    }

    float checkedCellSize([[maybe_unused]] std::string_view operation, const ColliderSettings& settings) {
      const float cellSize = settings.cellSize;

      OLY_ASSERT(std::isfinite(cellSize) && cellSize > 0.0f, "{}: ColliderSettings cellSize={:g} must be finite and greater than 0", operation, static_cast<double>(cellSize));

      return cellSize;
    }

    template <class ShapeComponent, class Posed, class ShapeQuery>
    void gather([[maybe_unused]] std::string_view operation, ShapeQuery& shapeQuery, ColliderSet& colliders) {
      using Gathered = GatheredCollider<Posed>;

      const app::BlockOutputs<Gathered> gathered = shapeQuery.template eachParallel<Gathered>(
        [](app::BlockContext<Gathered>& block, ecs::Entity entity, const essentials2d::WorldTransform& transform, const Collider& collider, const ShapeComponent& shape) {
          const Posed posed = shapes2d::pose(shapeOf(shape), transform);

          block.output(Gathered{entity, collider, posed, shapes2d::bounds(posed)});
        });

      gathered.each([&](const Gathered& collider) {
        const shapes2d::Aabb& bounds = collider.bounds;

        OLY_ASSERT(std::isfinite(bounds.minX) && std::isfinite(bounds.minY) && std::isfinite(bounds.maxX) && std::isfinite(bounds.maxY), "{} e={}:{}: the bounds of the collider are not finite", operation, collider.entity.index, collider.entity.generation);

        colliders.add(collider.entity, collider.collider, collider.shape, bounds);
      });
    }

    void gatherColliders(std::string_view operation, CircleColliders& circleColliders, BoxColliders& boxColliders, CapsuleColliders& capsuleColliders, ColliderSet& colliders) {
      colliders.clear();

      gather<shapes2d::CircleShape, shapes2d::WorldCircle>(operation, circleColliders, colliders);
      gather<shapes2d::BoxShape, shapes2d::Obb>(operation, boxColliders, colliders);
      gather<shapes2d::CapsuleShape, shapes2d::WorldCapsule>(operation, capsuleColliders, colliders);
    }

    // A query before the first Collision would find no collider otherwise, in a new game and in a restored one.
    void rebuildColliderIndex(CircleColliders circleColliders, BoxColliders boxColliders, CapsuleColliders capsuleColliders, app::Res<const ColliderSettings> settings, app::Res<ColliderIndex> index) {
      constexpr std::string_view operation = "rebuildColliderIndex";
      const float cellSize = checkedCellSize(operation, *settings);
      detail::ColliderIndexState& state = detail::ColliderIndexAccess::state(*index);

      gatherColliders(operation, circleColliders, boxColliders, capsuleColliders, state.colliders);

      state.grid.build(state.colliders, cellSize);
    }

    void detectContacts(
      CircleColliders circleColliders,
      BoxColliders boxColliders,
      CapsuleColliders capsuleColliders,
      app::Query<const Collider, ecs::With<shapes2d::CircleShape, shapes2d::BoxShape>> circleAndBox,
      app::Query<const Collider, ecs::With<shapes2d::CircleShape, shapes2d::CapsuleShape>> circleAndCapsule,
      app::Query<const Collider, ecs::With<shapes2d::BoxShape, shapes2d::CapsuleShape>> boxAndCapsule,
      app::Query<const Collider, ecs::Without<shapes2d::CircleShape, shapes2d::BoxShape, shapes2d::CapsuleShape>> noShape,
      app::Res<const ColliderSettings> settings,
      app::Res<Contacts> contacts,
      app::Res<ColliderIndex> index,
      app::Res<DetectionScratch> scratch,
      app::Events<ContactBegan> began,
      app::Events<ContactEnded> ended) {
      constexpr std::string_view operation = "detectContacts";
      const float cellSize = checkedCellSize(operation, *settings);

      rejectInvalidColliders(circleAndBox);
      rejectInvalidColliders(circleAndCapsule);
      rejectInvalidColliders(boxAndCapsule);
      rejectInvalidColliders(noShape);

      detail::ColliderIndexState& state = detail::ColliderIndexAccess::state(*index);

      gatherColliders(operation, circleColliders, boxColliders, capsuleColliders, state.colliders);

      state.grid.findCandidates(state.colliders, cellSize, scratch->candidates);

      scratch->touching.clear();
      collectTouching(state.colliders, scratch->candidates, scratch->touching);

      std::sort(scratch->touching.begin(), scratch->touching.end(), [](const TouchingPair& pair, const TouchingPair& other) static { return pairKeyLess(pair.pair, other.pair); });

      scratch->pairs.clear();

      for (const TouchingPair& touching : scratch->touching) {
        scratch->pairs.push_back(touching.pair);
      }

      emitChanges(contacts->pairs(), scratch->pairs, began, ended);

      std::swap(scratch->pairs, detail::ContactsAccess::pairs(*contacts));
    }

    // A movable collider has a Body and a Position and no Parent: it is its own root, so only a Child can share its hierarchy.
    ColliderRole roleOf(ecs::Entity entity, const app::Lookup<essentials2d::Position>& positions, const app::Lookup<const Body>& bodies, const app::Lookup<const essentials2d::Parent>& parents, const app::Lookup<const Sensor>& sensors) {
      if (sensors.has(entity)) {
        return ColliderRole::Sensor;
      }

      if (parents.has(entity)) {
        return ColliderRole::Child;
      }

      return bodies.has(entity) && positions.has(entity) ? ColliderRole::Movable : ColliderRole::Blocker;
    }

    ecs::Entity rootOf(ecs::Entity entity, const app::Lookup<const essentials2d::Parent>& parents) {
      while (const essentials2d::Parent* parent = parents.tryGet(entity)) {
        entity = parent->entity;
      }

      return entity;
    }

    void resolveContacts(
      app::Res<const ColliderSettings> settings,
      app::Res<const ColliderIndex> index,
      app::Res<const DetectionScratch> detection,
      app::Res<ResponseScratch> scratch,
      app::Lookup<essentials2d::Position> positions,
      app::Lookup<Body> bodies,
      app::Lookup<const Body> currentBodies,
      app::Lookup<const essentials2d::Parent> parents,
      app::Lookup<const Sensor> sensors) {
      const float slop = settings->penetrationSlop;

      OLY_ASSERT(std::isfinite(slop) && slop >= 0.0f, "resolveContacts: ColliderSettings penetrationSlop={:g} must be finite and >= 0", static_cast<double>(slop));

      const ColliderSet& colliders = detail::ColliderIndexAccess::state(*index).colliders;

      scratch->movers.clear();
      scratch->bodyPairs.clear();
      scratch->blockedPairs.clear();
      scratch->corrected.clear();

      scratch->roles.assign(colliders.size(), ColliderRole::Unknown);
      scratch->displacementX.assign(colliders.size(), 0.0f);
      scratch->displacementY.assign(colliders.size(), 0.0f);
      scratch->velocityX.assign(colliders.size(), 0.0f);
      scratch->velocityY.assign(colliders.size(), 0.0f);

      const auto roleAt = [&](uint32_t collider) {
        ColliderRole& role = scratch->roles[collider];

        if (role == ColliderRole::Unknown) {
          const ecs::Entity entity = colliders.entities[collider];

          role = roleOf(entity, positions, currentBodies, parents, sensors);

          if (role == ColliderRole::Movable) {
            const Body& body = currentBodies.get(entity);

            scratch->velocityX[collider] = body.velocityX;
            scratch->velocityY[collider] = body.velocityY;
            scratch->movers.push_back(collider);
          }
        }

        return role;
      };

      for (const TouchingPair& touching : detection->touching) {
        const ColliderRole firstRole = roleAt(touching.first);
        const ColliderRole secondRole = roleAt(touching.second);
        const bool firstMoves = firstRole == ColliderRole::Movable;
        const bool secondMoves = secondRole == ColliderRole::Movable;

        const bool needsNoCorrection = firstRole == ColliderRole::Sensor || secondRole == ColliderRole::Sensor || (!firstMoves && !secondMoves);

        if (needsNoCorrection) {
          continue;
        }

        if (firstMoves && secondMoves) {
          scratch->bodyPairs.push_back(SolidPair{touching.first, touching.second});
          continue;
        }

        const uint32_t mover = firstMoves ? touching.first : touching.second;
        const uint32_t blocker = firstMoves ? touching.second : touching.first;

        if (scratch->roles[blocker] == ColliderRole::Child && rootOf(colliders.entities[blocker], parents) == colliders.entities[mover]) {
          continue;
        }

        scratch->blockedPairs.push_back(SolidPair{mover, blocker});
      }

      resolvePairs(colliders, slop, *scratch);

      for (const uint32_t mover : scratch->movers) {
        const ecs::Entity entity = colliders.entities[mover];
        const float displacementX = scratch->displacementX[mover];
        const float displacementY = scratch->displacementY[mover];
        const Body& before = currentBodies.get(entity);

        if (displacementX != 0.0f || displacementY != 0.0f) {
          essentials2d::Position& position = positions.get(entity);

          position.x += displacementX;
          position.y += displacementY;

          scratch->corrected.push_back(entity);
        }

        if (scratch->velocityX[mover] != before.velocityX || scratch->velocityY[mover] != before.velocityY) {
          bodies.get(entity) = Body{scratch->velocityX[mover], scratch->velocityY[mover]};
        }
      }
    }

    void propagateCorrected(ecs::World& world) {
      const ResponseScratch& scratch = world.resource<ResponseScratch>();

      if (scratch.corrected.empty()) {
        return;
      }

      essentials2d::propagateFrom(world, scratch.corrected);
    }

  }

  void Plugin::install(app::Engine& engine) {
    engine.addPhase<Physics>(app::FixedStep{}).after<app::Update>().before<essentials2d::Propagation>();
    engine.addSystem<&integrate>(Physics{}, "physics2d.integrate");

    engine.addPhase<Collision>(app::FixedStep{}).after<essentials2d::Propagation>().before<app::UpdateAfter>();
    engine.addSystem<&detectContacts>(Collision{}, "physics2d.detectContacts");
    engine.addSystem<&resolveContacts>(Collision{}, "physics2d.resolveContacts").after<&detectContacts>();
    engine.addSystem<&propagateCorrected>(Collision{}, "physics2d.propagateCorrected").after<&resolveContacts>();

    engine.addSystem<&rebuildColliderIndex>(app::RebuildDerived{}, "physics2d.rebuildColliderIndex").after("rebuildHierarchy");

    engine.world().insertResource(ColliderSettings{DefaultCellSize, DefaultPenetrationSlop});
    engine.world().insertResource(Contacts{});
    engine.world().insertResource(ColliderIndex{});
    engine.world().insertResource(DetectionScratch{});
    engine.world().insertResource(ResponseScratch{});

    engine.saveResource("physics2d::Contacts", writeContacts, readContacts);
  }

}
