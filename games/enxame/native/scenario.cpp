#include "scenario.hpp"

#include <array>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>

#include "assets.hpp"
#include "oly/assets/file_source.hpp"
#include "oly/camera2d/plugin.hpp"
#include "oly/core/assert.hpp"
#include "oly/input/physical_button.hpp"
#include "railgun/plugin.hpp"
#include "schema.generated.hpp"
#include "streaming.hpp"
#include "systems.hpp"
#include "waves/plugin.hpp"
#include "workloads/s1_horde.hpp"
#include "workloads/s2_factory.hpp"
#include "workloads/s3_status.hpp"
#include "workloads/s4_save.hpp"
#include "workloads/s5_replay.hpp"
#include "workloads/s6_hierarchy.hpp"
#include "workloads/s7_streaming.hpp"
#include "workloads/s8_waves.hpp"
#include "workloads/s8w_waves.hpp"

namespace enxame {

  namespace {

    // Playable has no name, so no command line reaches it, and it shares S5's world.
    constexpr std::array<ScenarioInfo, 10> Table{{
      {"", workloads::S5Sizes, workloads::S5Seed, workloads::S5Run, ""},
      {"S1", workloads::S1Sizes, workloads::S1Seed, workloads::S1Run, ""},
      {"S2", workloads::S2Sizes, workloads::S2Seed, workloads::S2Run, ""},
      {"S3", workloads::S3Sizes, workloads::S3Seed, workloads::S3Run, ""},
      {"S4", workloads::S4Sizes, workloads::S4Seed, workloads::S4Run, ""},
      {"S5", workloads::S5Sizes, workloads::S5Seed, workloads::S5Run, ""},
      {"S6", workloads::S6Sizes, workloads::S6Seed, workloads::S6Run, ""},
      {"S7", workloads::S7Sizes, workloads::S7Seed, workloads::S7Run, ""},
      {"S8", workloads::S8Sizes, workloads::S8Seed, workloads::S8Run, ""},
      {"S8w", workloads::S8wSizes, workloads::S8wSeed, workloads::S8wRun, ""},
    }};

    constexpr std::array<ScenarioId, 9> Listed{ScenarioId::S1, ScenarioId::S2, ScenarioId::S3, ScenarioId::S4, ScenarioId::S5, ScenarioId::S6, ScenarioId::S7, ScenarioId::S8, ScenarioId::S8w};

    std::string sizesText(std::span<const uint32_t> sizes) {
      std::string text;

      for (const uint32_t size : sizes) {
        text += text.empty() ? "" : ", ";
        text += std::to_string(size);
      }

      return text;
    }

    void spawnHorde(oly::ecs::World& world, const TileMap& map, uint32_t size) {
      uint64_t& randomState = world.resource<game::Random>().state;

      for (uint32_t index = 0; index < size; ++index) {
        TilePosition tile{0, 0};

        do {
          tile = {static_cast<int32_t>(nextBelow(randomState, map.width())), static_cast<int32_t>(nextBelow(randomState, map.height()))};
        } while (map.blocked(tile) || (tile.x == map.base().x && tile.y == map.base().y));

        const float jitterX = (nextFloat(randomState) - 0.5f) * map.tileSize();
        const float jitterY = (nextFloat(randomState) - 0.5f) * map.tileSize();

        world.spawn(game::Enemy{}, oly::essentials2d::Position{map.centerX(tile) + jitterX, map.centerY(tile) + jitterY});
      }
    }

    // The map starts open: the rebuild phase draws the real one from game::MapSeed and the turrets, in a new world as in a restored one.
    void configureHorde(oly::app::Engine& engine, const HordeParameters& horde) {
      oly::ecs::World& world = engine.world();
      uint64_t unusedState = 0;

      world.insertResource(TileMap::generate(horde.mapWidth, horde.mapHeight, horde.tileSize, 0.0f, unusedState));
      world.insertResource(FlowField());
      world.insertResource(SpatialHash(0.0f, 0.0f, static_cast<float>(horde.mapWidth) * horde.tileSize, static_cast<float>(horde.mapHeight) * horde.tileSize, horde.tileSize));
      world.insertResource(HordeParameters(horde));
      world.insertResource(GatheredEnemies());

      engine.addSystem<&rebuildMap>(oly::app::RebuildDerived{}, "rebuildMap");
      engine.addSystem<&rebuildFlowField>(oly::app::RebuildDerived{}, "rebuildFlowField").after<&rebuildMap>();
    }

    void addHordeSystems(oly::app::Engine& engine) {
      engine.addSystem<&updateFlowField>(oly::app::UpdateBefore{}, "updateFlowField");
      engine.addSystem<&rebuildSpatialHash>(oly::app::Update{}, "rebuildSpatialHash");
      engine.addSystem<&moveHorde>(oly::app::Update{}, "moveHorde").after<&rebuildSpatialHash>();
    }

    // The seed draws the map on a copy; what the draw leaves of the generator goes to game::Random, which spawns the horde.
    void createHorde(const ScenarioInfo& info, uint32_t size, oly::app::Engine& engine) {
      oly::ecs::World& world = engine.world();
      const HordeParameters& horde = world.resource<HordeParameters>();

      uint64_t randomState = info.seed;
      const TileMap map = TileMap::generate(horde.mapWidth, horde.mapHeight, horde.tileSize, horde.obstacleRate, randomState);

      world.insertResource(game::MapSeed{info.seed});
      world.insertResource(game::Random{randomState});
      world.resource<oly::camera2d::Camera>() = oly::camera2d::Camera{map.centerX(map.base()), map.centerY(map.base()), 1.0f};
      spawnHorde(world, map, size);
    }

    void configureHordeScenario(oly::app::Engine& engine) {
      configureHorde(engine, workloads::S1Horde);
      addHordeSystems(engine);
    }

    // S3 is S1's horde plus the status toggles of toggleStatus.
    void configureStatusHorde(oly::app::Engine& engine) {
      configureHorde(engine, workloads::S3Horde);
      engine.world().insertResource(StatusToggles{workloads::S3ToggleProbability, 0});
      addHordeSystems(engine);
      engine.addSystem<&toggleStatus>(oly::app::UpdateAfter{}, "toggleStatus");
    }

#if ENXAME_HAS_ASSET_LOADERS
    // The Engine's own "file" source reads under EngineConfig::assetRoot; the region files are under assetDirectory.
    void readChunksThroughTheAssetServer(oly::app::Engine& engine, const std::string& assetDirectory) {
      engine.provideService<oly::assets::AssetSource>("enxame", std::make_unique<oly::assets::FileSource>(assetDirectory));
      engine.chooseService<oly::assets::AssetSource>("enxame");
      registerAssetLoaders(engine.assets());
      engine.world().insertResource(ChunkLeases());
    }
#endif

    // S7 is S1's horde beside the camera's walk; the simulation never reads the chunks.
    void configureStreaming(oly::app::Engine& engine, const std::string& assetDirectory, ChunkSource chunkSource) {
      configureHorde(engine, workloads::S7Horde);
      engine.world().insertResource(CameraPathCursor());
      addHordeSystems(engine);
      engine.addSystem<&moveCameraOnPath>(oly::app::UpdateBefore{}, "moveCameraOnPath");

#if ENXAME_HAS_ASSET_LOADERS
      if (chunkSource == ChunkSource::AssetServer) {
        readChunksThroughTheAssetServer(engine, assetDirectory);
        engine.addSystem<&streamChunks>(oly::app::UpdateBefore{}, "streamChunks").after<&moveCameraOnPath>();

        return;
      }
#endif

      static_cast<void>(chunkSource);
      engine.world().insertResource(NaiveChunkStore(assetDirectory));
      engine.addSystem<&streamChunksNaive>(oly::app::UpdateBefore{}, "streamChunksNaive").after<&moveCameraOnPath>();
    }

    void configureHierarchy(oly::app::Engine& engine) {
      engine.addSystem<&moveVehicles>(oly::app::Update{}, "moveVehicles");
    }

    // Vehicle i drives a circle around the i-th point of a grid; its four turrets are children at local (+-offset, +-offset).
    void createHierarchy(uint32_t size, oly::app::Engine& engine) {
      oly::ecs::World& world = engine.world();
      const VehicleParameters& vehicles = workloads::S6Vehicles;

      for (uint32_t index = 0; index < size; ++index) {
        const float centerX = static_cast<float>(index % vehicles.columns) * vehicles.spacing;
        const float centerY = static_cast<float>(index / vehicles.columns) * vehicles.spacing;

        const oly::ecs::Entity vehicle = world.spawn(game::Vehicle{}, oly::essentials2d::Position{centerX + vehicles.radius, centerY}, oly::essentials2d::Rotation{0.0f}, game::VehicleMotion{centerX, centerY, vehicles.radius, 0.0f, vehicles.angularSpeed});

        for (const float signX : {-1.0f, 1.0f}) {
          for (const float signY : {-1.0f, 1.0f}) {
            world.spawn(game::VehicleTurret{}, oly::essentials2d::Position{signX * vehicles.turretOffset, signY * vehicles.turretOffset}, oly::essentials2d::Parent{vehicle});
          }
        }
      }

      const uint32_t rows = (size + vehicles.columns - 1) / vehicles.columns;

      world.resource<oly::camera2d::Camera>() = oly::camera2d::Camera{static_cast<float>(vehicles.columns - 1) * vehicles.spacing / 2.0f, static_cast<float>(rows - 1) * vehicles.spacing / 2.0f, 0.2f};
    }

    template <auto Spawn>
    void configureWaves(const WaveParameters& parameters, uint32_t size, oly::app::Engine& engine) {
      oly::ecs::World& world = engine.world();

      world.insertResource(WaveParameters(parameters));
      world.insertResource(WaveSize{size});
      world.resource<waves::WaveClock>().stepsPerWave = parameters.stepsPerWave;
      engine.addSystem<Spawn>(oly::app::UpdateBefore{}, "spawnWave").inStates({waves::intermission}).template before<waves::Clock>();
      engine.addSystem<&clearWave>(oly::app::UpdateBefore{}, "clearWave").inStates({waves::assault}).before<waves::Clock>();
    }

    void createWaves(ScenarioId scenario, oly::app::Engine& engine) {
      engine.world().insertResource(game::Random{scenarioInfo(scenario).seed});
      engine.world().resource<oly::camera2d::Camera>() = oly::camera2d::Camera{0.0f, 0.0f, 0.3f};
    }

    // The belt of each assembler is true state; assemblerOfBelt is derived from it by rebuildBelts.
    void configureFactory(oly::app::Engine& engine) {
      engine.world().insertResource(Belts());
      engine.world().insertResource(FactoryParameters(workloads::S2Factory));

      engine.addSystem<&rebuildBelts>(oly::app::RebuildDerived{}, "rebuildBelts");
      engine.addSystem<&moveBeltItems>(oly::app::Update{}, "moveBeltItems");
      engine.addSystem<&runAssemblers>(oly::app::Update{}, "runAssemblers").after<&moveBeltItems>();
    }

    // Belt b runs along y = beltSpacing * b from x = 0; its assembler sits one tile after the belt's end.
    void createFactory(uint32_t size, oly::app::Engine& engine) {
      oly::ecs::World& world = engine.world();
      const FactoryParameters& factory = workloads::S2Factory;

      const float beltLength = static_cast<float>(factory.beltTiles) * factory.tileSize;
      const uint32_t itemsPerBelt = size / factory.assemblers;

      for (uint32_t belt = 0; belt < factory.assemblers; ++belt) {
        const float y = static_cast<float>(belt) * factory.beltSpacing;

        world.spawn(game::Assembler{belt, 0, 0.0f}, oly::essentials2d::Position{beltLength + factory.tileSize, y});

        for (uint32_t item = 0; item < itemsPerBelt; ++item) {
          const float offset = beltLength / static_cast<float>(itemsPerBelt) * static_cast<float>(item);

          world.spawn(game::BeltItem{belt, offset}, oly::essentials2d::Position{offset, y});
        }
      }

      world.resource<oly::camera2d::Camera>() = oly::camera2d::Camera{(beltLength + factory.tileSize) / 2.0f, static_cast<float>(factory.assemblers - 1) * factory.beltSpacing / 2.0f, 1.0f};
    }

    void configurePlayableWorld(oly::app::Engine& engine) {
      configureHorde(engine, workloads::S5Horde);
      engine.world().insertResource(CombatParameters(workloads::S5Combat));
      engine.world().insertResource(HitEnemies());

      // placeTurret goes before updateFlowField, so the field sees the new tile in the same step.
      engine.addSystem<&placeTurret>(oly::app::UpdateBefore{}, "placeTurret").before<&updateFlowField>();
      addHordeSystems(engine);
      engine.addSystem<&fireTurrets>(oly::app::UpdateAfter{}, "fireTurrets");
      engine.addSystem<&moveProjectiles>(oly::app::UpdateAfter{}, "moveProjectiles").after<&fireTurrets>().before<railgun::Railgun>();
    }

    // S5's world, with the chunks around the camera streamed as S7 streams them; nothing reads them until phase 6 draws them.
    void configurePlayableGame(oly::app::Engine& engine, const std::string& assetDirectory) {
      configurePlayableWorld(engine);

      const HordeParameters& horde = engine.world().resource<HordeParameters>();
      const float mapWidth = static_cast<float>(horde.mapWidth) * horde.tileSize;
      const float mapHeight = static_cast<float>(horde.mapHeight) * horde.tileSize;

      engine.world().resource<oly::camera2d::CameraBounds>() = oly::camera2d::CameraBounds{0.0f, 0.0f, mapWidth, mapHeight};

#if ENXAME_HAS_ASSET_LOADERS
      readChunksThroughTheAssetServer(engine, assetDirectory);
      engine.addSystem<&streamChunks>(oly::app::UpdateBefore{}, "streamChunks");
#else
      static_cast<void>(assetDirectory);
#endif
    }

  }

  std::optional<ScenarioId> parseScenario(std::string_view name) {
    for (const ScenarioId scenario : Listed) {
      if (scenarioInfo(scenario).name == name) {
        return scenario;
      }
    }

    return std::nullopt;
  }

  const ScenarioInfo& scenarioInfo(ScenarioId scenario) {
    return Table[std::to_underlying(scenario)];
  }

  std::span<const ScenarioId> listedScenarios() {
    return Listed;
  }

  bool checkScenario(ScenarioId scenario, std::optional<uint32_t> size) {
    const ScenarioInfo& info = scenarioInfo(scenario);

    if (!info.blockedReason.empty()) {
      std::fprintf(stderr, "enxame: %.*s is blocked: %.*s\n", static_cast<int>(info.name.size()), info.name.data(), static_cast<int>(info.blockedReason.size()), info.blockedReason.data());
      return false;
    }

    if (size) {
      bool frozen = false;

      for (const uint32_t candidate : info.sizes) {
        frozen = frozen || candidate == *size;
      }

      if (!frozen) {
        std::fprintf(stderr, "enxame: size %u is not one of %.*s's: %s\n", *size, static_cast<int>(info.name.size()), info.name.data(), sizesText(info.sizes).c_str());
        return false;
      }
    }

    return true;
  }

  void configureScenario(ScenarioId scenario, uint32_t size, oly::app::Engine& engine, const std::string& assetDirectory, ChunkSource chunkSource) {
    OLY_ASSERT(scenarioInfo(scenario).blockedReason.empty() && scenario != ScenarioId::S4, "configureScenario: scenario {} is blocked or is the measurement of S1 and S2", std::to_underlying(scenario));

    engine.actions().bind(game::place, oly::input::MouseButton::Left);
    engine.world().resource<oly::camera2d::Viewport>() = oly::camera2d::Viewport{LogicalWidth, LogicalHeight};

    switch (scenario) {
      case ScenarioId::S1:
        configureHordeScenario(engine);
        break;
      case ScenarioId::S2:
        configureFactory(engine);
        break;
      case ScenarioId::S3:
        configureStatusHorde(engine);
        break;
      case ScenarioId::S6:
        configureHierarchy(engine);
        break;
      case ScenarioId::S7:
        configureStreaming(engine, assetDirectory, chunkSource);
        break;
      case ScenarioId::S8:
        configureWaves<&spawnWave>(workloads::S8Waves, size, engine);
        break;
      case ScenarioId::S8w:
        configureWaves<&spawnMutatingWave>(workloads::S8wWaves, size, engine);
        break;
      case ScenarioId::Playable:
        configurePlayableGame(engine, assetDirectory);
        break;
      default:
        configurePlayableWorld(engine);
        break;
    }
  }

  void createWorld(ScenarioId scenario, uint32_t size, oly::app::Engine& engine) {
    OLY_ASSERT(scenarioInfo(scenario).blockedReason.empty() && scenario != ScenarioId::S4, "createWorld: scenario {} is blocked or is the measurement of S1 and S2", std::to_underlying(scenario));

    switch (scenario) {
      case ScenarioId::S2:
        createFactory(size, engine);
        break;
      case ScenarioId::S6:
        createHierarchy(size, engine);
        break;
      case ScenarioId::S8:
      case ScenarioId::S8w:
        createWaves(scenario, engine);
        break;
      case ScenarioId::S1:
      case ScenarioId::S3:
      case ScenarioId::S7:
        createHorde(scenarioInfo(scenario), size, engine);
        break;
      default:
        createHorde(scenarioInfo(ScenarioId::S5), size, engine);
        break;
    }
  }

}
