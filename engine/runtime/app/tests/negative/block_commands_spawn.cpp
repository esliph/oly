#include "oly/app/system_descriptor.hpp"
#include "oly/app/system_parameters.hpp"

namespace {

  struct Position {
    float x = 0;
  };

  // A block cannot spawn: reserving an entity index writes the entity store that the other blocks read.
  void spawnsInBlock(oly::app::Query<const Position> positions) {
    positions.eachParallel([](oly::app::BlockContext<oly::app::NoOutput>& block, const Position&) { block.commands().spawn(); });
  }

}

template const oly::app::SystemDescriptor& oly::app::systemDescriptor<&spawnsInBlock>();
