#include "mutations.hpp"
#include "systems.hpp"
#include "workloads/s8w_waves.hpp"

namespace enxame {

  namespace {

    template <class Modifier>
    void addModifierByChance(oly::app::Commands& commands, uint64_t& randomState, float probability, oly::ecs::Entity entity) {
      if (chance(randomState, probability)) {
        commands.add(entity, Modifier{});
      }
    }

  }

  // The modifier tags have no behaviour: S8 only counts the archetypes they make.
  void spawnWave(oly::app::Res<game::Random> random, oly::app::Res<const waves::WaveClock> clock, oly::app::Res<const WaveSize> size, oly::app::Res<const WaveParameters> parameters, oly::app::Commands commands) {
    if (clock->stepInWave != 0) {
      return;
    }

    const float side = parameters->areaSide;
    const float probability = parameters->modifierProbability;

    for (uint32_t index = 0; index < size->enemies; ++index) {
      const float x = (nextFloat(random->state) - 0.5f) * side;
      const float y = (nextFloat(random->state) - 0.5f) * side;
      const oly::ecs::Entity enemy = commands.spawn(game::Enemy{}, oly::essentials2d::Position{x, y});

      addModifierByChance<game::Armored>(commands, random->state, probability, enemy);
      addModifierByChance<game::Swift>(commands, random->state, probability, enemy);
      addModifierByChance<game::Regenerating>(commands, random->state, probability, enemy);
      addModifierByChance<game::Shielded>(commands, random->state, probability, enemy);
      addModifierByChance<game::Explosive>(commands, random->state, probability, enemy);
      addModifierByChance<game::Splitting>(commands, random->state, probability, enemy);
      addModifierByChance<game::Cloaked>(commands, random->state, probability, enemy);
      addModifierByChance<game::Enraged>(commands, random->state, probability, enemy);
    }
  }

  // Wave w draws from the tags [w, w + MutationWindow) of the pool, so the tag w + MutationWindow - 1 is in no earlier wave.
  void spawnMutatingWave(oly::app::Res<game::Random> random, oly::app::Res<const waves::WaveClock> clock, oly::app::Res<const WaveSize> size, oly::app::Res<const WaveParameters> parameters, oly::app::Commands commands) {
    if (clock->stepInWave != 0) {
      return;
    }

    const float side = parameters->areaSide;
    const float probability = parameters->modifierProbability;
    const std::array<oly::ecs::ComponentId, workloads::MutationPoolSize>& ids = mutationIds();

    for (uint32_t index = 0; index < size->enemies; ++index) {
      const float x = (nextFloat(random->state) - 0.5f) * side;
      const float y = (nextFloat(random->state) - 0.5f) * side;
      const oly::ecs::Entity enemy = commands.spawn(game::Enemy{}, oly::essentials2d::Position{x, y});

      for (uint32_t offset = 0; offset < workloads::MutationWindow; ++offset) {
        if (chance(random->state, probability)) {
          commands.addById(enemy, ids[clock->wavesCompleted + offset], nullptr);
        }
      }
    }
  }

  void clearWave(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Res<const waves::WaveClock> clock, oly::app::Commands commands) {
    if (clock->stepInWave != clock->stepsPerWave - 1) {
      return;
    }

    enemies.each([&](oly::ecs::Entity entity, const oly::essentials2d::Position&) {
      commands.destroy(entity);
    });
  }

}
