#include "oly/lights/plugin.hpp"

#include "oly/app/controls.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/input/action_map.hpp"
#include "oly/lights/schema.generated.hpp"

namespace oly::lights {
  namespace {
    void switchLight(app::Res<PressCount> presses, app::Res<const input::ActionMap> actions, app::StateRequest<Light> request, const app::StepInfo& step) {
      if (!actions->button(toggle).pressed) {
        return;
      }

      ++presses->value;
      request.request(step.state(light) == off ? on : off);
    }
  }

  void Plugin::install(app::Engine& engine) {
    engine.world().insertResource(PressCount{});
    system_ = engine.addSystem<&switchLight>(app::Update{}, "switchLight").id();
  }
}
