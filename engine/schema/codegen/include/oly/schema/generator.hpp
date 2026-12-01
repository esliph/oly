#pragma once

#include <ostream>
#include <span>
#include <string_view>

namespace oly::schema {
  // The oly-schema command line: `[<game.oly>] [--plugin <name>=<file.oly> ...] [--engine-plugin <name>=<file.oly> ...] [--uses <name>=<name>[,<name>...] ...] --emit <emitter>=<target> [--emit ...]`,
  // the --plugin, --uses and --emit arguments in any order; the --plugin order is the install order (mergeSchemas), and
  // --uses lists, for a plugin given by --plugin, every plugin whose namespaces its file may name. Returns 0, or
  // 1 after writing one error line to `errors`. Checks every --emit before writing anything; writes each file whole,
  // creating its directory.
  int runGenerator(std::span<const std::string_view> arguments, std::ostream& errors);
}
