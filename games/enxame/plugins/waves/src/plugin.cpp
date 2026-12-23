#include "waves/plugin.hpp"

#include "oly/app/controls.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "waves/schema.generated.hpp"

namespace waves {

  namespace {

    void advanceWaves(oly::app::Res<WaveClock> clock, oly::app::StateRequest<Waves> request) {
      if (clock->stepInWave == 0) {
        request.request(assault);
      } else if (clock->stepInWave == clock->stepsPerWave - 1) {
        request.request(intermission);
        clock->wavesCompleted += 1;
      }

      clock->stepInWave = (clock->stepInWave + 1) % clock->stepsPerWave;
    }

  }

  void Plugin::install(oly::app::Engine& engine) {
    if (engine.world().tryResource<WaveClock>() == nullptr) {
      engine.world().insertResource(WaveClock{60, 0, 0});
    }

    engine.addSystem<&advanceWaves>(oly::app::UpdateBefore{}, "advanceWaves").inSet<Clock>();
  }

}
