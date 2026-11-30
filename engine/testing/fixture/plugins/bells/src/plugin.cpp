#include "oly/bells/plugin.hpp"

#include "oly/app/controls.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/bells/schema.generated.hpp"
#include "oly/input/action_map.hpp"

namespace oly::bells {
  namespace {
    void ringBell(app::Res<PressCount> presses, app::Res<const input::ActionMap> actions, app::StateRequest<Bell> request, const app::StepInfo& step) {
      if (!actions->button(ring).pressed) {
        return;
      }

      ++presses->value;
      request.request(step.state(bell) == silent ? ringing : silent);
    }
  }

  void Plugin::install(app::Engine& engine) {
    engine.world().insertResource(PressCount{});
    system_ = engine.addSystem<&ringBell>(app::Update{}, "ringBell").id();
  }
}
