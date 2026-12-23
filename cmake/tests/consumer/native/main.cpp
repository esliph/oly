#include <cstdio>
#include <string_view>

#include "oly/app/build_info.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/ecs/world.hpp"
#include "schema.generated.hpp"
#include "tagger/plugin.hpp"

int main(int argumentCount, char** arguments) {
  // Unused on purpose: the game's own warnings stay warnings, because a subproject does not add -Werror to it. The
  // consumer test fails if the compiler stops reporting this one.
  int unusedOnPurpose = 0;

  const oly::app::BuildInfo& info = oly::app::buildInfo();

  const bool describesThisBuild = std::string_view(info.game) == "consumer" && std::string_view(info.gameVersion) == "" && !info.distribution;

  if (!describesThisBuild) {
    return 1;
  }

  const std::string_view mode = argumentCount > 1 ? arguments[1] : "";

  if (mode == "--info") {
    std::printf("%s %s\n", info.engineVersion, info.engineCommit);
    return 0;
  }

  oly::ecs::World world;
  oly::app::Engine engine(world);

  oly::app::setUpGame(engine);
  world.spawn(game::Player{}, game::Badge{{1}}, oly::essentials2d::Position{1.0f, 2.0f});

  if (world.tryResource<tagger::Installed>() == nullptr) {
    return 1;
  }

  // The assert is inside a compiled function of the engine, not in a header: it follows the configuration of the library.
  if (mode == "--break-contract") {
    world.advanceChangeTick(0);
  }

  std::puts("consumer ok");

  return 0;
}
