#pragma once

#include "oly/app/system_parameters.hpp"
#include "oly/camera2d/plugin.hpp"
#include "oly/ecs/query.hpp"
#include "oly/input/action_map.hpp"
#include "resources.hpp"
#include "schema.generated.hpp"
#include "waves/plugin.hpp"

namespace enxame {

  // Playable world and S5.
  void placeTurret(oly::app::Res<TileMap> map, oly::app::Res<const oly::camera2d::Camera> camera, oly::app::Res<const oly::camera2d::Viewport> viewport, oly::app::Res<const oly::input::ActionMap> actionMap, oly::app::Commands commands);
  void fireTurrets(oly::app::Query<game::Turret, const oly::essentials2d::Position> turrets, oly::app::Res<const SpatialHash> hash, oly::app::Res<const CombatParameters> combat, oly::app::Commands commands, const oly::app::StepInfo& step);
  void moveProjectiles(oly::app::Query<oly::essentials2d::Position, game::Projectile> projectiles, oly::app::Res<const SpatialHash> hash, oly::app::Res<const CombatParameters> combat, oly::app::Res<HitEnemies> hitEnemies, oly::app::Commands commands, const oly::app::StepInfo& step);

  // The horde: S1, S3 and the playable world.
  void updateFlowField(oly::app::Res<const TileMap> map, oly::app::Res<FlowField> flowField);
  void rebuildSpatialHash(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Res<SpatialHash> hash, oly::app::Res<GatheredEnemies> gathered);
  void moveHorde(oly::app::Query<oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Res<const SpatialHash> hash, oly::app::Res<const FlowField> flowField, oly::app::Res<const TileMap> map, oly::app::Res<const HordeParameters> horde, oly::app::Res<game::Random> random, const oly::app::StepInfo& step);

  // S2.
  void moveBeltItems(oly::app::Query<game::BeltItem, oly::essentials2d::Position> items, oly::app::Lookup<game::Assembler> assemblers, oly::app::Res<const Belts> belts, oly::app::Res<const FactoryParameters> factory, oly::app::Commands commands, const oly::app::StepInfo& step);
  void runAssemblers(oly::app::Query<game::Assembler> assemblers, oly::app::Res<const FactoryParameters> factory, oly::app::Commands commands, const oly::app::StepInfo& step);

  // The rebuild phase: what a new world and a restored one derive from their true state.
  void rebuildMap(oly::app::Res<TileMap> map, oly::app::Res<const game::MapSeed> seed, oly::app::Res<const HordeParameters> horde, oly::app::Query<const game::Turret, const oly::essentials2d::Position> turrets);
  void rebuildFlowField(oly::app::Res<const TileMap> map, oly::app::Res<FlowField> flowField);
  void rebuildBelts(oly::app::Query<const game::Assembler> assemblers, oly::app::Res<Belts> belts, oly::app::Res<const FactoryParameters> factory);

  // S3, S6, S8 and S8w.
  void toggleStatus(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Lookup<const game::Burning> burning, oly::app::Lookup<const game::Slowed> slowed, oly::app::Lookup<const game::Stunned> stunned, oly::app::Res<game::Random> random, oly::app::Res<StatusToggles> toggles, oly::app::Commands commands);
  void moveVehicles(oly::app::Query<oly::essentials2d::Position, oly::essentials2d::Rotation, game::VehicleMotion> vehicles, const oly::app::StepInfo& step);
  void spawnWave(oly::app::Res<game::Random> random, oly::app::Res<const waves::WaveClock> clock, oly::app::Res<const WaveSize> size, oly::app::Res<const WaveParameters> parameters, oly::app::Commands commands);
  void spawnMutatingWave(oly::app::Res<game::Random> random, oly::app::Res<const waves::WaveClock> clock, oly::app::Res<const WaveSize> size, oly::app::Res<const WaveParameters> parameters, oly::app::Commands commands);
  void clearWave(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Res<const waves::WaveClock> clock, oly::app::Commands commands);

}
