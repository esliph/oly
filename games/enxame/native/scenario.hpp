#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "oly/app/engine.hpp"
#include "resources.hpp"
#include "workload.hpp"

namespace enxame {
  enum class ScenarioId : uint8_t { Playable,
                                    S1,
                                    S2,
                                    S3,
                                    S4,
                                    S5,
                                    S6,
                                    S7,
                                    S8,
                                    S8w };

  // Where S7 and the playable game read their chunks: the asset server, or S7's baseline, the naive store.
  enum class ChunkSource : uint8_t { AssetServer,
                                     NaiveStore };

  struct ScenarioInfo {
    std::string_view name; // "S1"; empty for an id with no row
    std::span<const uint32_t> sizes; // the frozen sizes; empty when blocked
    uint64_t seed;
    RunLength run;
    std::string_view blockedReason; // empty when runnable
  };

  std::optional<ScenarioId> parseScenario(std::string_view name); // only names with a row in the table
  const ScenarioInfo& scenarioInfo(ScenarioId scenario);
  std::span<const ScenarioId> listedScenarios(); // S1..S8 and S8w with a row, in order

  // Prints the reason to stderr and returns false when the scenario is blocked, or when size is not one of its frozen
  // sizes (checked in that order). A missing size is valid: the caller picks the first one.
  bool checkScenario(ScenarioId scenario, std::optional<uint32_t> size);

  // Binds game::place to the left mouse button, inserts the scenario's resources from its configuration and registers its systems, with the
  // rebuild systems of what it derives. The Engine already ran setUpGame. A restored game calls it, then Engine::restore.
  // Only S7 and the playable game read assetDirectory, the folder of the region files, and chunkSource; they alone register
  // asset loaders. A web build has no asset loaders, so its S7 always takes the naive store.
  void configureScenario(ScenarioId scenario, uint32_t size, oly::app::Engine& engine, const std::string& assetDirectory = {}, ChunkSource chunkSource = ChunkSource::AssetServer);

  // Draws the true state of a new game: the seeds, the camera and the entities. Call it after configureScenario.
  void createWorld(ScenarioId scenario, uint32_t size, oly::app::Engine& engine);
}
