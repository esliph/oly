#include <cmath>

#include "systems.hpp"

namespace enxame {

  namespace {

    // An enemy that reached the base; the draws for its new tile happen after the loop, in block order, so they are the
    // draws a serial loop makes on any thread count.
    struct Respawn {
      oly::essentials2d::Position* position;
    };

    // A random free tile on the border of the map. Bounded: a map that blocks its whole border still gets an answer.
    TilePosition randomBorderTile(const TileMap& map, uint64_t& randomState) {
      const uint32_t perimeter = 2 * (map.width() + map.height()) - 4;
      TilePosition tile{0, 0};

      for (uint32_t attempt = 0; attempt < 64; ++attempt) {
        const uint32_t slot = nextBelow(randomState, perimeter);

        if (slot < map.width()) {
          tile = {static_cast<int32_t>(slot), 0};
        } else if (slot < 2 * map.width()) {
          tile = {static_cast<int32_t>(slot - map.width()), static_cast<int32_t>(map.height()) - 1};
        } else if (slot < 2 * map.width() + map.height() - 2) {
          tile = {0, static_cast<int32_t>(slot - 2 * map.width()) + 1};
        } else {
          tile = {static_cast<int32_t>(map.width()) - 1, static_cast<int32_t>(slot - 2 * map.width() - map.height() + 2) + 1};
        }

        if (!map.blocked(tile)) {
          break;
        }
      }

      return tile;
    }

  }

  void updateFlowField(oly::app::Res<const TileMap> map, oly::app::Res<FlowField> flowField) {
    if (map->version() != flowField->builtVersion()) {
      flowField->build(*map);
    }
  }

  void rebuildSpatialHash(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Res<SpatialHash> hash, oly::app::Res<GatheredEnemies> gathered) {
    gathered->entities.clear();
    gathered->xs.clear();
    gathered->ys.clear();

    enemies.each([&](oly::ecs::Entity entity, const oly::essentials2d::Position& position) {
      gathered->entities.push_back(entity);
      gathered->xs.push_back(position.x);
      gathered->ys.push_back(position.y);
    });

    hash->rebuild(gathered->entities, gathered->xs, gathered->ys);
  }

  void moveHorde(oly::app::Query<oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Res<const SpatialHash> hash, oly::app::Res<const FlowField> flowField, oly::app::Res<const TileMap> map, oly::app::Res<const HordeParameters> horde, oly::app::Res<game::Random> random, const oly::app::StepInfo& step) {
    const float deltaTime = step.fixedDeltaTime;
    const TilePosition baseTile = map->base();
    const float baseX = map->centerX(baseTile);
    const float baseY = map->centerY(baseTile);

    oly::app::BlockOutputs<Respawn> respawns = enemies.eachParallel<Respawn>([&](oly::app::BlockContext<Respawn>& block, oly::essentials2d::Position& position) {
      const float toBaseX = baseX - position.x;
      const float toBaseY = baseY - position.y;

      if (toBaseX * toBaseX + toBaseY * toBaseY < horde->tileSize * horde->tileSize) {
        block.output(Respawn{&position});
        return;
      }

      const Direction direction = flowField->direction(map->tileAt(position.x, position.y));
      float directionX = static_cast<float>(direction.x);
      float directionY = static_cast<float>(direction.y);

      if (direction.x == 0 && direction.y == 0) {
        directionX = toBaseX;
        directionY = toBaseY;
      }

      const float directionLength = std::sqrt(directionX * directionX + directionY * directionY);
      float velocityX = directionX / directionLength * horde->enemySpeed;
      float velocityY = directionY / directionLength * horde->enemySpeed;

      hash->forEachWithin(position.x, position.y, horde->separationRadius, [&](oly::ecs::Entity, float otherX, float otherY) {
        const float deltaX = position.x - otherX;
        const float deltaY = position.y - otherY;
        const float distanceSquared = deltaX * deltaX + deltaY * deltaY;

        if (distanceSquared == 0.0f) {
          return;
        }

        const float distance = std::sqrt(distanceSquared);
        const float push = (1.0f - distance / horde->separationRadius) * horde->separationStrength / distance;

        velocityX += deltaX * push;
        velocityY += deltaY * push;
      });

      position.x += velocityX * deltaTime;
      position.y += velocityY * deltaTime;
    });

    // Nothing in the loop reads a respawned position: the spatial hash was built before it.
    respawns.each([&](const Respawn& respawn) {
      const TilePosition tile = randomBorderTile(*map, random->state);

      respawn.position->x = map->centerX(tile);
      respawn.position->y = map->centerY(tile);
    });
  }

}
