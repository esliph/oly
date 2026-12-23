#include "oly/counting/plugin.hpp"

#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/counting/schema.generated.hpp"

namespace oly::counting {

  namespace {

    void count(app::Query<Counter> counters) {
      counters.each([](Counter& counter) { ++counter.value; });
    }

    void extractTotal(app::Query<const Counter> counters, app::Res<CounterTotal> total) {
      uint32_t sum = 0;

      counters.each([&sum](const Counter& counter) { sum += counter.value; });

      total->value = sum;
    }

  }

  void Plugin::install(app::Engine& engine) {
    engine.world().insertResource(CounterTotal{});

    engine.addPhase<CountingPhase>(app::FixedStep{}).after<app::Update>().before<app::UpdateAfter>();
    system_ = engine.addSystem<&count>(CountingPhase{}, "count").inSet<Counting>().id();
    engine.addSystem<&extractTotal>(app::Extract{}, "counting.extractTotal");
  }

}
