#include "window_sprites.hpp"

#include <cstdint>
#include <utility>

#include "oly/app/system_parameters.hpp"
#include "oly/render2d/schema.generated.hpp"
#include "railgun/schema.generated.hpp"
#include "schema.generated.hpp"

namespace enxame {

  namespace {

    constexpr uint16_t PlaceholderRectangles = 4;
    constexpr int16_t EntityLayer = 1;

    enum class Kind : uint16_t { Enemy,
                                 Turret,
                                 Projectile,
                                 BeltItem,
                                 Assembler,
                                 Vehicle,
                                 VehicleTurret,
                                 Slug };

    template <class Tag>
    using Bare = oly::app::Query<oly::ecs::With<Tag>, oly::ecs::Without<oly::render2d::Sprite>>;

    template <class Tag>
    void attach(Bare<Tag>& entities, oly::app::Commands& commands, const WindowAtlas& atlas, Kind kind, float size) {
      const uint16_t rectangle = std::to_underlying(kind) % PlaceholderRectangles;

      entities.each([&](oly::ecs::Entity entity) { commands.add(entity, oly::render2d::Sprite{atlas.handle, rectangle, size, size, 255, 255, 255, 255, EntityLayer, 0.0f}); });
    }

    void attachSprites(Bare<game::Enemy> enemies, Bare<game::Turret> turrets, Bare<game::Projectile> projectiles, Bare<game::BeltItem> beltItems, Bare<game::Assembler> assemblers, Bare<game::Vehicle> vehicles, Bare<game::VehicleTurret> vehicleTurrets, Bare<railgun::Body> slugs, oly::app::Res<const WindowAtlas> atlas, oly::app::Commands commands) {
      attach(enemies, commands, *atlas, Kind::Enemy, 4.0f);
      attach(turrets, commands, *atlas, Kind::Turret, 8.0f);
      attach(projectiles, commands, *atlas, Kind::Projectile, 2.0f);
      attach(beltItems, commands, *atlas, Kind::BeltItem, 3.0f);
      attach(assemblers, commands, *atlas, Kind::Assembler, 8.0f);
      attach(vehicles, commands, *atlas, Kind::Vehicle, 6.0f);
      attach(vehicleTurrets, commands, *atlas, Kind::VehicleTurret, 3.0f);
      attach(slugs, commands, *atlas, Kind::Slug, 3.0f);
    }

  }

  void addWindowSprites(oly::app::Engine& engine) {
    engine.addSystem<&attachSprites>(WindowSync{}, "attachSprites");
  }

}
