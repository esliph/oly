#include "railgun/plugin.hpp"

#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/camera2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/input/action_map.hpp"
#include "oly/physics2d/schema.generated.hpp"
#include "railgun/schema.generated.hpp"

namespace railgun {

  namespace {

    void fireRailgun(oly::app::Res<const oly::input::ActionMap> actionMap, oly::app::Res<const oly::camera2d::Camera> camera, oly::app::Commands commands) {
      if (!actionMap->button(fire).pressed) {
        return;
      }

      commands.spawn(oly::essentials2d::Position{camera->x, camera->y}, oly::physics2d::Body{SlugSpeed, 0.0f}, Body{SlugLife});
    }

    void expireSlugs(oly::app::Query<Body> slugs, oly::app::Commands commands, const oly::app::StepInfo& step) {
      slugs.each([&](oly::ecs::Entity entity, Body& slug) {
        slug.life -= step.fixedDeltaTime;

        if (slug.life <= 0.0f) {
          commands.destroy(entity);
        }
      });
    }

  }

  void Plugin::install(oly::app::Engine& engine) {
    engine.addSystem<&fireRailgun>(oly::app::UpdateAfter{}, "fireRailgun").inSet<Railgun>();
    engine.addSystem<&expireSlugs>(oly::app::UpdateAfter{}, "expireSlugs").inSet<Railgun>();
  }

}
