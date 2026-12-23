#pragma once

#include <cstdint>
#include <filesystem>

namespace enxame {

  // Writes the 16 region files, enxame.tileset and enxame.atlas of the map drawn from `seed` into `directory`, which it
  // creates. false, after printing the reason to stderr, when a file cannot be written.
  bool writeAssets(const std::filesystem::path& directory, uint64_t seed);

}
