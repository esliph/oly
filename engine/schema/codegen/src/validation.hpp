#pragma once

#include <string_view>
#include <vector>

#include "oly/schema/schema.hpp"

namespace oly::schema {
  void validateSchema(const Schema& schema);

  // A plugin file declares components, tags, events and actions; a state is refused until a plugin may declare machines.
  void validatePluginSchema(const Schema& schema);
}
