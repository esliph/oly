#pragma once

#include <ostream>
#include <span>
#include <string_view>

namespace oly::schema {

  // The oly-schema command line. The --plugin order is the install order (mergeSchemas), and --uses lists every plugin whose
  // namespaces the file of its plugin may name. Checks every --emit before writing anything. Returns 0, or 1 after writing one
  // error line to `errors`.
  int runGenerator(std::span<const std::string_view> arguments, std::ostream& errors);

}
