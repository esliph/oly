#include "oly/app/system_descriptor.hpp"
#include "oly/app/system_parameters.hpp"

namespace {

  struct Health {
    int value = 0;
  };

  void blocksOverChanged(oly::app::Query<Health, oly::ecs::Changed<Health>> healths) {
    healths.eachBlock([](auto) {});
  }

}

template const oly::app::SystemDescriptor& oly::app::systemDescriptor<&blocksOverChanged>();
