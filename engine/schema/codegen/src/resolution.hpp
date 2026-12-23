#pragma once

#include <span>
#include <string_view>

#include "oly/schema/schema.hpp"

namespace oly::schema {

  void resolveSchema(Schema& schema, std::string_view namespaceName, std::span<const Schema* const> visible);

}
