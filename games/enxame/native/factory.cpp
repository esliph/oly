#include <algorithm>

#include "systems.hpp"

namespace enxame {

  void moveBeltItems(oly::app::Query<game::BeltItem, oly::essentials2d::Position> items, oly::app::Lookup<game::Assembler> assemblers, oly::app::Res<const Belts> belts, oly::app::Res<const FactoryParameters> factory, oly::app::Commands commands, const oly::app::StepInfo& step) {
    const float beltLength = static_cast<float>(factory->beltTiles) * factory->tileSize;
    const float distance = factory->itemSpeed * step.fixedDeltaTime;

    items.each([&](oly::ecs::Entity item, game::BeltItem& beltItem, oly::essentials2d::Position& position) {
      beltItem.offset += distance;

      if (beltItem.offset >= beltLength) {
        game::Assembler& assembler = assemblers.get(belts->assemblerOfBelt[beltItem.belt]);

        if (assembler.stock < factory->assemblerCapacity) {
          assembler.stock += 1;
          commands.destroy(item);

          return;
        }

        beltItem.offset = beltLength;
      }

      position.x = beltItem.offset;
    });
  }

  void runAssemblers(oly::app::Query<game::Assembler> assemblers, oly::app::Res<const FactoryParameters> factory, oly::app::Commands commands, const oly::app::StepInfo& step) {
    const float deltaTime = step.fixedDeltaTime;

    assemblers.each([&](game::Assembler& assembler) {
      assembler.timer = std::max(assembler.timer - deltaTime, 0.0f);

      if (assembler.timer > 0.0f || assembler.stock == 0) {
        return;
      }

      assembler.stock -= 1;
      assembler.timer = factory->craftSeconds;
      commands.spawn(game::BeltItem{assembler.belt, 0.0f}, oly::essentials2d::Position{0.0f, static_cast<float>(assembler.belt) * factory->beltSpacing});
    });
  }

}
