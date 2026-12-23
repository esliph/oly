#include "oly/tuning/plugin.hpp"

#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"

namespace oly::tuning {

  namespace {

    void applyGain(app::FrameRes<const FrameSettings> settings, app::FrameRes<AppliedGain> applied) {
      applied->value = settings->gain;
    }

    void addStep(app::Res<const SimulationSettings> settings, app::Res<Total> total) {
      total->value += settings->step;
    }

  }

  Plugin::Plugin(Config config)
    : config_(config) {}

  void Plugin::install(app::Engine& engine) {
    engine.insertFrameResource(config_.frame);
    engine.insertFrameResource(AppliedGain{});
    engine.world().insertResource(config_.simulation);
    engine.world().insertResource(Total{});

    engine.addSystem<&applyGain>(app::Render{}, "tuning.applyGain");
    engine.addSystem<&addStep>(app::Update{}, "tuning.addStep");
  }

}
