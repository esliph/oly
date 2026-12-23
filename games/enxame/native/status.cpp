#include "systems.hpp"

namespace enxame {

  namespace {

    template <class Status>
    void toggle(oly::app::Lookup<const Status> statuses, oly::app::Commands& commands, oly::ecs::Entity entity) {
      if (statuses.has(entity)) {
        commands.remove<Status>(entity);
      } else {
        commands.add(entity, Status{});
      }
    }

  }

  // An entity toggles at most once per step, so the toggles of a step equal its archetype moves.
  void toggleStatus(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Lookup<const game::Burning> burning, oly::app::Lookup<const game::Slowed> slowed, oly::app::Lookup<const game::Stunned> stunned, oly::app::Res<game::Random> random, oly::app::Res<StatusToggles> toggles, oly::app::Commands commands) {
    toggles->lastStep = 0;

    enemies.each([&](oly::ecs::Entity entity, const oly::essentials2d::Position&) {
      if (!chance(random->state, toggles->probability)) {
        return;
      }

      switch (nextBelow(random->state, 3)) {
        case 0:
          toggle(burning, commands, entity);
          break;
        case 1:
          toggle(slowed, commands, entity);
          break;
        default:
          toggle(stunned, commands, entity);
          break;
      }

      toggles->lastStep += 1;
    });
  }

}
