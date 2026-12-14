#include "oly/physics2d/plugin.hpp"

#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/physics2d/schema.generated.hpp"

namespace oly::physics2d {
  namespace {
    void integrate(app::Query<essentials2d::Position, const Body> bodies, const app::StepInfo& step) {
      const float deltaTime = step.fixedDeltaTime;

      bodies.each([deltaTime](essentials2d::Position& position, const Body& body) {
        position.x += body.velocityX * deltaTime;
        position.y += body.velocityY * deltaTime;
      });
    }
  }

  void Plugin::install(app::Engine& engine) {
    engine.addPhase<Physics>(app::FixedStep{}).after<app::Update>().before<essentials2d::Propagation>();
    engine.addSystem<&integrate>(Physics{}, "physics2d.integrate");
    engine.addPhase<Collision>(app::FixedStep{}).after<essentials2d::Propagation>().before<app::UpdateAfter>();
    engine.world().insertResource(ColliderSettings{DefaultCellSize});
    engine.world().insertResource(Contacts{});
  }
}
