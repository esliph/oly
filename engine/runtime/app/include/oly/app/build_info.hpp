#pragma once

namespace oly::app {

  struct BuildInfo {
    const char* game;
    const char* gameVersion;
    const char* engineVersion;
    const char* engineCommit;
    bool distribution;
  };

  const BuildInfo& buildInfo() noexcept;

}
