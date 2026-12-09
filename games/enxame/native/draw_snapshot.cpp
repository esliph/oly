#include "draw_snapshot.hpp"

#include "oly/app/system_parameters.hpp"
#include "oly/ecs/query.hpp"
#include "railgun/schema.generated.hpp"
#include "schema.generated.hpp"

namespace enxame {
  namespace {
    constexpr float EnemySize = 4.0f;
    constexpr float TurretSize = 8.0f;
    constexpr float ProjectileSize = 2.0f;
    constexpr float BeltItemSize = 3.0f;
    constexpr float AssemblerSize = 8.0f;
    constexpr float VehicleSize = 6.0f;
    constexpr float VehicleTurretSize = 3.0f;
    constexpr float SlugSize = 3.0f;

    template <class Tag>
    using Tagged = oly::app::Query<const oly::essentials2d::WorldTransform, oly::ecs::With<Tag>>;

    // The WorldTransform already holds the parent chain.
    template <class Tag>
    void appendTagged(Tagged<Tag>& entities, std::vector<Sprite>& sprites, Color color, float size) {
      entities.each([&](const oly::essentials2d::WorldTransform& transform) { sprites.push_back(Sprite{transform.x, transform.y, size, color}); });
    }

    void extractMap(oly::app::Res<const TileMap> map, oly::app::ExtractInto<DrawSnapshot> snapshot) {
      if (snapshot->mapFilled && snapshot->mapVersion == map->version()) {
        return;
      }

      snapshot->blockedTiles.clear();

      for (uint32_t y = 0; y < map->height(); ++y) {
        for (uint32_t x = 0; x < map->width(); ++x) {
          const TilePosition tile{static_cast<int32_t>(x), static_cast<int32_t>(y)};

          if (map->blocked(tile)) {
            snapshot->blockedTiles.push_back(tile);
          }
        }
      }

      snapshot->base = map->base();
      snapshot->tileSize = map->tileSize();
      snapshot->mapVersion = map->version();
      snapshot->mapFilled = true;
    }

    void extractSprites(Tagged<game::Enemy> enemies, Tagged<game::Turret> turrets, Tagged<game::Projectile> projectiles, Tagged<game::BeltItem> beltItems, Tagged<game::Assembler> assemblers, Tagged<game::Vehicle> vehicles, Tagged<game::VehicleTurret> vehicleTurrets, Tagged<railgun::Body> slugs, oly::app::Res<const oly::camera2d::Camera> camera, oly::app::ExtractInto<DrawSnapshot> snapshot) {
      snapshot->sprites.clear();
      snapshot->camera = *camera;

      appendTagged(enemies, snapshot->sprites, {220, 60, 60}, EnemySize);
      appendTagged(turrets, snapshot->sprites, {80, 140, 255}, TurretSize);
      appendTagged(projectiles, snapshot->sprites, {255, 220, 80}, ProjectileSize);
      appendTagged(beltItems, snapshot->sprites, {170, 170, 170}, BeltItemSize);
      appendTagged(assemblers, snapshot->sprites, {230, 140, 40}, AssemblerSize);
      appendTagged(vehicles, snapshot->sprites, {80, 200, 120}, VehicleSize);
      appendTagged(vehicleTurrets, snapshot->sprites, {160, 240, 170}, VehicleTurretSize);
      appendTagged(slugs, snapshot->sprites, {240, 240, 255}, SlugSize);
    }
  }

  void addDrawExtraction(oly::app::Engine& engine, std::string_view before) {
    const bool hasMap = engine.world().tryResource<TileMap>() != nullptr;
    engine.addSnapshot<DrawSnapshot>();

    if (hasMap) {
      engine.addSystem<&extractMap>(oly::app::Extract{}, "extractMap");
    }

    oly::app::SystemBuilder sprites = engine.addSystem<&extractSprites>(oly::app::Extract{}, "extractSprites");

    if (hasMap) {
      sprites.after<&extractMap>();
    }

    if (!before.empty()) {
      sprites.before(before);
    }
  }
}
