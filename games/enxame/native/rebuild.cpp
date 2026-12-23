#include "systems.hpp"

namespace enxame {

  // The map is derived: the seed draws the obstacles again, and every turret blocks its own tile.
  void rebuildMap(oly::app::Res<TileMap> map, oly::app::Res<const game::MapSeed> seed, oly::app::Res<const HordeParameters> horde, oly::app::Query<const game::Turret, const oly::essentials2d::Position> turrets) {
    uint64_t randomState = seed->seed;

    *map = TileMap::generate(horde->mapWidth, horde->mapHeight, horde->tileSize, horde->obstacleRate, randomState);

    turrets.each([&](const game::Turret&, const oly::essentials2d::Position& position) {
      map->block(map->tileAt(position.x, position.y));
    });
  }

  void rebuildFlowField(oly::app::Res<const TileMap> map, oly::app::Res<FlowField> flowField) {
    flowField->build(*map);
  }

  void rebuildBelts(oly::app::Query<const game::Assembler> assemblers, oly::app::Res<Belts> belts, oly::app::Res<const FactoryParameters> factory) {
    belts->assemblerOfBelt.assign(factory->assemblers, oly::ecs::NullEntity);

    assemblers.each([&](oly::ecs::Entity entity, const game::Assembler& assembler) {
      belts->assemblerOfBelt[assembler.belt] = entity;
    });
  }

}
