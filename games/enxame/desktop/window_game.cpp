#include "window_game.hpp"

#include <SDL3/SDL_render.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "draw_snapshot.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/camera2d/plugin.hpp"
#include "oly/ecs/query.hpp"
#include "oly/input/action_map.hpp"
#include "oly/input/physical_button.hpp"
#include "oly/native_host/surface.hpp"
#include "railgun/schema.generated.hpp"
#include "schema.generated.hpp"

namespace enxame {
  namespace {
    constexpr int WindowWidth = 1280;
    constexpr int WindowHeight = 720;

    ScenarioId windowScenario = ScenarioId::Playable;
    uint32_t windowSize = 0;
    std::string windowAssetDirectory;

    float screenX(const oly::camera2d::Camera& camera, float worldX) {
      return (worldX - camera.x) * camera.zoom + LogicalWidth / 2.0f;
    }

    float screenY(const oly::camera2d::Camera& camera, float worldY) {
      return (worldY - camera.y) * camera.zoom + LogicalHeight / 2.0f;
    }

    void fillSquare(SDL_Renderer* renderer, float centerX, float centerY, float side) {
      const SDL_FRect rectangle{centerX - side / 2.0f, centerY - side / 2.0f, side, side};

      SDL_RenderFillRect(renderer, &rectangle);
    }

    // At least one pixel wide.
    void drawSprites(SDL_Renderer* renderer, const DrawSnapshot& snapshot, const oly::camera2d::Camera& camera) {
      Color current{0, 0, 0};
      float currentSize = -1.0f;
      float side = 0.0f;
      bool colorSet = false;

      for (const Sprite& sprite : snapshot.sprites) {
        if (!colorSet || sprite.color.red != current.red || sprite.color.green != current.green || sprite.color.blue != current.blue) {
          SDL_SetRenderDrawColor(renderer, sprite.color.red, sprite.color.green, sprite.color.blue, 255);
          current = sprite.color;
          colorSet = true;
        }

        if (sprite.size != currentSize) {
          side = std::max(1.0f, sprite.size * camera.zoom);
          currentSize = sprite.size;
        }

        fillSquare(renderer, screenX(camera, sprite.x), screenY(camera, sprite.y), side);
      }
    }

    void drawMap(oly::app::FrameRes<const oly::native_host::Surface> surface, oly::app::Extracted<DrawSnapshot> snapshot, oly::app::FrameRes<const oly::camera2d::LateCamera> late) {
      const oly::camera2d::Camera& camera = late->camera;
      const float tileSize = snapshot->tileSize;
      const float halfWidth = LogicalWidth / 2.0f / camera.zoom;
      const float halfHeight = LogicalHeight / 2.0f / camera.zoom;
      const float side = tileSize * camera.zoom;
      const auto centerOf = [tileSize](int32_t tile) { return (static_cast<float>(tile) + 0.5f) * tileSize; };

      SDL_SetRenderDrawColor(surface->renderer(), 60, 60, 70, 255);

      for (const TilePosition tile : snapshot->blockedTiles) {
        const float centerX = centerOf(tile.x);
        const float centerY = centerOf(tile.y);

        if (std::abs(centerX - camera.x) <= halfWidth + tileSize && std::abs(centerY - camera.y) <= halfHeight + tileSize) {
          fillSquare(surface->renderer(), screenX(camera, centerX), screenY(camera, centerY), side);
        }
      }

      SDL_SetRenderDrawColor(surface->renderer(), 255, 255, 255, 255);
      fillSquare(surface->renderer(), screenX(camera, centerOf(snapshot->base.x)), screenY(camera, centerOf(snapshot->base.y)), side);
    }

    void drawEntities(oly::app::FrameRes<const oly::native_host::Surface> surface, oly::app::Extracted<DrawSnapshot> snapshot, oly::app::FrameRes<const oly::camera2d::LateCamera> late) {
      drawSprites(surface->renderer(), *snapshot, late->camera);
    }
  }

  void setWindowScenario(ScenarioId scenario, uint32_t size, std::string assetDirectory) {
    windowScenario = scenario;
    windowSize = size;
    windowAssetDirectory = std::move(assetDirectory);
  }

  EnxameGame::EnxameGame()
    : Game({"enxame", WindowWidth, WindowHeight}, {.threadCount = 0, .pipelined = true}) {}

  void EnxameGame::onStart(oly::app::Engine& engine, oly::native_host::Window& window) {
    using oly::input::Key;

    oly::input::ActionMap& actionMap = engine.actions();
    actionMap.bind(oly::camera2d::pan, {Key::W, Key::S, Key::A, Key::D});
    actionMap.bind(oly::camera2d::zoomIn, Key::E);
    actionMap.bind(oly::camera2d::zoomOut, Key::Q);
    actionMap.bind(railgun::fire, Key::Space);

    SDL_SetRenderLogicalPresentation(window.renderer(), LogicalWidth, LogicalHeight, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    configureScenario(windowScenario, windowSize, engine, windowAssetDirectory);
    createWorld(windowScenario, windowSize, engine);

    addDrawExtraction(engine);

    if (engine.world().tryResource<TileMap>() != nullptr) {
      engine.addSystem<&drawMap>(oly::app::Render{}, "drawMap");
      engine.addSystem<&drawEntities>(oly::app::Render{}, "drawEntities").after<&drawMap>();
    } else {
      engine.addSystem<&drawEntities>(oly::app::Render{}, "drawEntities");
    }
  }
}
