#include "window_game.hpp"

#include <SDL3/SDL_render.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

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
    constexpr float EnemySize = 4.0f;
    constexpr float TurretSize = 8.0f;
    constexpr float ProjectileSize = 2.0f;
    constexpr float BeltItemSize = 3.0f;
    constexpr float AssemblerSize = 8.0f;
    constexpr float VehicleSize = 6.0f;
    constexpr float VehicleTurretSize = 3.0f;
    constexpr float SlugSize = 3.0f;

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

    struct Color {
      uint8_t red;
      uint8_t green;
      uint8_t blue;
    };

    // Every entity with Tag, from its WorldTransform (it already holds the parent chain), at least one pixel wide.
    template <class Tag>
    void drawTagged(oly::app::Query<const oly::essentials2d::WorldTransform, oly::ecs::With<Tag>> entities, SDL_Renderer* renderer, const oly::camera2d::Camera& camera, Color color, float size) {
      const float side = std::max(1.0f, size * camera.zoom);

      SDL_SetRenderDrawColor(renderer, color.red, color.green, color.blue, 255);

      entities.each([&](const oly::essentials2d::WorldTransform& transform) {
        fillSquare(renderer, screenX(camera, transform.x), screenY(camera, transform.y), side);
      });
    }

    void drawMap(oly::app::FrameRes<const oly::native_host::Surface> surface, oly::app::Res<const oly::camera2d::Camera> camera, oly::app::Res<const TileMap> map) {
      const float halfWidth = LogicalWidth / 2.0f / camera->zoom;
      const float halfHeight = LogicalHeight / 2.0f / camera->zoom;
      const TilePosition first = map->tileAt(camera->x - halfWidth, camera->y - halfHeight);
      const TilePosition last = map->tileAt(camera->x + halfWidth, camera->y + halfHeight);
      const int32_t firstX = std::max(first.x, 0);
      const int32_t firstY = std::max(first.y, 0);
      const int32_t lastX = std::min(last.x, static_cast<int32_t>(map->width()) - 1);
      const int32_t lastY = std::min(last.y, static_cast<int32_t>(map->height()) - 1);
      const float side = map->tileSize() * camera->zoom;

      SDL_SetRenderDrawColor(surface->renderer(), 60, 60, 70, 255);

      for (int32_t y = firstY; y <= lastY; ++y) {
        for (int32_t x = firstX; x <= lastX; ++x) {
          if (map->blocked({x, y})) {
            fillSquare(surface->renderer(), screenX(*camera, map->centerX({x, y})), screenY(*camera, map->centerY({x, y})), side);
          }
        }
      }

      SDL_SetRenderDrawColor(surface->renderer(), 255, 255, 255, 255);
      fillSquare(surface->renderer(), screenX(*camera, map->centerX(map->base())), screenY(*camera, map->centerY(map->base())), side);
    }

    void drawEntities(oly::app::Query<const oly::essentials2d::WorldTransform, oly::ecs::With<game::Enemy>> enemies, oly::app::Query<const oly::essentials2d::WorldTransform, oly::ecs::With<game::Turret>> turrets, oly::app::Query<const oly::essentials2d::WorldTransform, oly::ecs::With<game::Projectile>> projectiles, oly::app::Query<const oly::essentials2d::WorldTransform, oly::ecs::With<game::BeltItem>> beltItems, oly::app::Query<const oly::essentials2d::WorldTransform, oly::ecs::With<game::Assembler>> assemblers, oly::app::Query<const oly::essentials2d::WorldTransform, oly::ecs::With<game::Vehicle>> vehicles, oly::app::Query<const oly::essentials2d::WorldTransform, oly::ecs::With<game::VehicleTurret>> vehicleTurrets, oly::app::Query<const oly::essentials2d::WorldTransform, oly::ecs::With<railgun::Body>> slugs, oly::app::FrameRes<const oly::native_host::Surface> surface, oly::app::Res<const oly::camera2d::Camera> camera) {
      drawTagged(enemies, surface->renderer(), *camera, {220, 60, 60}, EnemySize);
      drawTagged(turrets, surface->renderer(), *camera, {80, 140, 255}, TurretSize);
      drawTagged(projectiles, surface->renderer(), *camera, {255, 220, 80}, ProjectileSize);
      drawTagged(beltItems, surface->renderer(), *camera, {170, 170, 170}, BeltItemSize);
      drawTagged(assemblers, surface->renderer(), *camera, {230, 140, 40}, AssemblerSize);
      drawTagged(vehicles, surface->renderer(), *camera, {80, 200, 120}, VehicleSize);
      drawTagged(vehicleTurrets, surface->renderer(), *camera, {160, 240, 170}, VehicleTurretSize);
      drawTagged(slugs, surface->renderer(), *camera, {240, 240, 255}, SlugSize);
    }
  }

  void setWindowScenario(ScenarioId scenario, uint32_t size, std::string assetDirectory) {
    windowScenario = scenario;
    windowSize = size;
    windowAssetDirectory = std::move(assetDirectory);
  }

  EnxameGame::EnxameGame()
    : Game({"enxame", WindowWidth, WindowHeight}) {}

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

    if (engine.world().tryResource<TileMap>() != nullptr) {
      engine.addSystem<&drawMap>(oly::app::Render{}, "drawMap");
      engine.addSystem<&drawEntities>(oly::app::Render{}, "drawEntities").after<&drawMap>();
    } else {
      engine.addSystem<&drawEntities>(oly::app::Render{}, "drawEntities");
    }
  }
}
