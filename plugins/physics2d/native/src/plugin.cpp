#include "oly/physics2d/plugin.hpp"

#include <algorithm>
#include <cmath>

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

namespace oly::physics2d {
  namespace {
    template <class Shape>
    struct GatheredCollider {
      ecs::Entity entity;
      Collider collider;
      Shape shape;
      shapes2d::Aabb bounds;
    };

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
      OLY_ASSERT(false, "detectContacts e=%u:%u type=%.*s: needs exactly one of CircleShape, BoxShape, CapsuleShape", offender.index, offender.generation, static_cast<int>(typeName.size()), typeName.data());
    }

    template <class ShapeComponent, class Posed, class ShapeQuery>
    void gather(ShapeQuery& shapeQuery, ColliderSet& colliders) {
      using Gathered = GatheredCollider<Posed>;

      const app::BlockOutputs<Gathered> gathered = shapeQuery.template eachParallel<Gathered>(
        [](app::BlockContext<Gathered>& block, ecs::Entity entity, const essentials2d::WorldTransform& transform, const Collider& collider, const ShapeComponent& shape) {
          const Posed posed = shapes2d::pose(shapeOf(shape), transform);

          block.output(Gathered{entity, collider, posed, shapes2d::bounds(posed)});
        });

      gathered.each([&colliders](const Gathered& collider) {
        const shapes2d::Aabb& bounds = collider.bounds;

        OLY_ASSERT(std::isfinite(bounds.minX) && std::isfinite(bounds.minY) && std::isfinite(bounds.maxX) && std::isfinite(bounds.maxY), "detectContacts e=%u:%u: the bounds of the collider are not finite", collider.entity.index, collider.entity.generation);

        colliders.add(collider.entity, collider.collider, collider.shape, bounds);
      });
    }

    void detectContacts(
      app::Query<const essentials2d::WorldTransform, const Collider, const shapes2d::CircleShape> circleColliders,
      app::Query<const essentials2d::WorldTransform, const Collider, const shapes2d::BoxShape> boxColliders,
      app::Query<const essentials2d::WorldTransform, const Collider, const shapes2d::CapsuleShape> capsuleColliders,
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
      const float cellSize = settings->cellSize;

      OLY_ASSERT(std::isfinite(cellSize) && cellSize > 0.0f, "detectContacts: ColliderSettings cellSize=%g must be finite and greater than 0", static_cast<double>(cellSize));

      rejectInvalidColliders(circleAndBox);
      rejectInvalidColliders(circleAndCapsule);
      rejectInvalidColliders(boxAndCapsule);
      rejectInvalidColliders(noShape);

      detail::ColliderIndexState& state = detail::ColliderIndexAccess::state(*index);

      state.colliders.clear();
      gather<shapes2d::CircleShape, shapes2d::WorldCircle>(circleColliders, state.colliders);
      gather<shapes2d::BoxShape, shapes2d::Obb>(boxColliders, state.colliders);
      gather<shapes2d::CapsuleShape, shapes2d::WorldCapsule>(capsuleColliders, state.colliders);

      state.grid.findCandidates(state.colliders, cellSize, scratch->candidates);

      scratch->touching.clear();
      collectTouching(state.colliders, scratch->candidates, scratch->touching);

      std::sort(scratch->touching.begin(), scratch->touching.end(), pairKeyLess);

      emitChanges(contacts->pairs(), scratch->touching, began, ended);

      std::swap(scratch->touching, detail::ContactsAccess::pairs(*contacts));
    }
  }

  void Plugin::install(app::Engine& engine) {
    engine.addPhase<Physics>(app::FixedStep{}).after<app::Update>().before<essentials2d::Propagation>();
    engine.addSystem<&integrate>(Physics{}, "physics2d.integrate");
    engine.addPhase<Collision>(app::FixedStep{}).after<essentials2d::Propagation>().before<app::UpdateAfter>();
    engine.addSystem<&detectContacts>(Collision{}, "physics2d.detectContacts");
    engine.world().insertResource(ColliderSettings{DefaultCellSize});
    engine.world().insertResource(Contacts{});
    engine.world().insertResource(ColliderIndex{});
    engine.world().insertResource(DetectionScratch{});
  }
}
