#include <SDL3/SDL.h>

#include <vector>

#include "oly/app/engine.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/ecs/query.hpp"
#include "oly/ecs/world.hpp"
#include "oly/native_host/game.hpp"
#include "oly/native_host/surface.hpp"
#include "schema.generated.hpp"
#include "systems.hpp"

namespace {
  constexpr int LogicalWidth = 640;
  constexpr int LogicalHeight = 360;
  constexpr float PlayerSize = 16.0f;

  // What the draw reads: filled in Extract, where a system may read the World, and read in Render, where it may not.
  struct PlayerSnapshot {
    std::vector<oly::essentials2d::Position> positions;
  };

  void extractPlayers(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::ExtractInto<PlayerSnapshot> snapshot) {
    snapshot->positions.clear();

    players.each([&](const oly::essentials2d::Position& position) { snapshot->positions.push_back(position); });
  }

  void draw(oly::app::Extracted<PlayerSnapshot> snapshot, oly::app::FrameRes<const oly::native_host::Surface> surface) {
    SDL_Renderer* renderer = surface->renderer();

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);

    for (const oly::essentials2d::Position& position : snapshot->positions) {
      const SDL_FRect box{position.x - PlayerSize / 2, position.y - PlayerSize / 2, PlayerSize, PlayerSize};
      SDL_RenderFillRect(renderer, &box);
    }
  }

  class MyGame : public oly::native_host::Game {
   public:
    MyGame()
      : Game({"@GAME_NAME@", LogicalWidth, LogicalHeight}) {}

    void onStart(oly::app::Engine& engine, oly::native_host::Window& window) override {
      engine.actions().bind(game::move, {oly::input::Key::W, oly::input::Key::S, oly::input::Key::A, oly::input::Key::D});
      engine.addSnapshot<PlayerSnapshot>();
      engine.addSystem<&movePlayer>(oly::app::Update{}, "movePlayer");
      engine.addSystem<&extractPlayers>(oly::app::Extract{}, "extractPlayers");
      engine.addSystem<&draw>(oly::app::Render{}, "draw");

      engine.world().spawn(game::Player{}, oly::essentials2d::Position{LogicalWidth / 2.0f, LogicalHeight / 2.0f});
    }
  };
}

int main(int argumentCount, char** arguments) {
  return oly::native_host::runGame<MyGame>(argumentCount, arguments);
}
