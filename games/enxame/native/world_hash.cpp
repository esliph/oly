#include "world_hash.hpp"

#include <algorithm>
#include <array>
#include <type_traits>
#include <vector>

#include "hashing.hpp"
#include "mutations.hpp"
#include "schema.generated.hpp"

namespace enxame {

  namespace {

    // The components are plain floats: a size that is not the sum of the members means padding, whose bytes are not
    // defined and would make the hash differ between runs.
    static_assert(sizeof(oly::essentials2d::Position) == 2 * sizeof(float));
    static_assert(sizeof(game::Turret) == sizeof(float));
    static_assert(sizeof(game::Projectile) == 3 * sizeof(float));
    static_assert(sizeof(game::BeltItem) == sizeof(uint32_t) + sizeof(float));
    static_assert(sizeof(game::Assembler) == 2 * sizeof(uint32_t) + sizeof(float));
    static_assert(sizeof(game::VehicleMotion) == 5 * sizeof(float));

    template <class T>
    uint64_t foldBytes(uint64_t hash, const T& value) {
      static_assert(std::is_trivially_copyable_v<T>);

      return fnv1a(hash, &value, sizeof(T));
    }

    // A one-byte presence flag, then the component's bytes when the entity has it. A tag has no bytes.
    template <class T>
    uint64_t foldComponent(uint64_t hash, oly::ecs::World& world, oly::ecs::Entity entity) {
      const uint8_t present = world.has<T>(entity) ? 1 : 0;

      hash = fnv1a(hash, &present, sizeof(present));

      if constexpr (!std::is_empty_v<T>) {
        if (present) {
          hash = foldBytes(hash, world.get<T>(entity));
        }
      }

      return hash;
    }

    // Only an entity with a mutation tag folds its 64 presence bytes, so the hash of every scenario without S8w's tags does not move.
    uint64_t foldMutations(uint64_t hash, oly::ecs::World& world, oly::ecs::Entity entity) {
      const std::array<oly::ecs::ComponentId, workloads::MutationPoolSize>& ids = mutationIds();

      const bool tagged = std::any_of(ids.begin(), ids.end(), [&](oly::ecs::ComponentId id) {
        return world.hasById(entity, id);
      });

      if (!tagged) {
        return hash;
      }

      for (const oly::ecs::ComponentId id : ids) {
        const uint8_t present = world.hasById(entity, id) ? 1 : 0;

        hash = fnv1a(hash, &present, sizeof(present));
      }

      return hash;
    }

  }

  uint64_t worldHash(oly::ecs::World& world) {
    std::vector<oly::ecs::Entity> entities;

    world.query<const oly::essentials2d::Position>().each([&](oly::ecs::Entity entity, const oly::essentials2d::Position&) {
      entities.push_back(entity);
    });

    std::sort(entities.begin(), entities.end(), [](oly::ecs::Entity left, oly::ecs::Entity right) static {
      return left.index != right.index ? left.index < right.index : left.generation < right.generation;
    });

    uint64_t hash = FnvOffsetBasis;

    for (const oly::ecs::Entity entity : entities) {
      hash = fnv1a(hash, &entity.index, sizeof(entity.index));
      hash = fnv1a(hash, &entity.generation, sizeof(entity.generation));
      hash = foldBytes(hash, world.get<oly::essentials2d::Position>(entity));
      hash = foldComponent<game::Enemy>(hash, world, entity);
      hash = foldComponent<game::Burning>(hash, world, entity);
      hash = foldComponent<game::Slowed>(hash, world, entity);
      hash = foldComponent<game::Stunned>(hash, world, entity);
      hash = foldComponent<game::Vehicle>(hash, world, entity);
      hash = foldComponent<game::VehicleTurret>(hash, world, entity);
      hash = foldComponent<game::Armored>(hash, world, entity);
      hash = foldComponent<game::Swift>(hash, world, entity);
      hash = foldComponent<game::Regenerating>(hash, world, entity);
      hash = foldComponent<game::Shielded>(hash, world, entity);
      hash = foldComponent<game::Explosive>(hash, world, entity);
      hash = foldComponent<game::Splitting>(hash, world, entity);
      hash = foldComponent<game::Cloaked>(hash, world, entity);
      hash = foldComponent<game::Enraged>(hash, world, entity);
      hash = foldComponent<game::Turret>(hash, world, entity);
      hash = foldComponent<game::Projectile>(hash, world, entity);
      hash = foldComponent<game::BeltItem>(hash, world, entity);
      hash = foldComponent<game::Assembler>(hash, world, entity);
      hash = foldComponent<game::VehicleMotion>(hash, world, entity);

      hash = foldMutations(hash, world, entity);
    }

    return hash;
  }

}
