#include <cstdio>
#include <string_view>

#include "oly/app/build_info.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/ecs/world.hpp"
#include "schema.generated.hpp"

int main() {
  // Unused on purpose: the game's own warnings stay warnings, because a subproject does not add -Werror to it. The
  // consumer test fails if the compiler stops reporting this one.
  int unusedOnPurpose = 0;

  const oly::app::BuildInfo& info = oly::app::buildInfo();

  if (std::string_view(info.game) != "consumer" || std::string_view(info.gameVersion) != "" || info.distribution) {
    return 1;
  }

  oly::ecs::World world;
  oly::app::Engine engine(world);
  oly::app::setUpGame(engine);
  world.spawn(game::Player{}, oly::essentials2d::Position{1.0f, 2.0f});

  std::puts("consumer ok");
  return 0;
}
