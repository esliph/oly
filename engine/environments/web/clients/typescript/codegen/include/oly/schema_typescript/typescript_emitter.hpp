#pragma once

#include <filesystem>
#include <vector>

#include "oly/schema/emitter.hpp"
#include "oly/schema/schema.hpp"

namespace oly::schema_typescript {
  // One module per namespace that declares something, `<directory>/<namespace>.generated.ts`, in install order and the
  // game's last: one exported constant per entry and the default Namespace. Throws oly::schema::SchemaError for an
  // action or state whose name cannot be a TypeScript constant.
  std::vector<oly::schema::EmittedFile> emitTypescript(const oly::schema::Schema& schema, const std::filesystem::path& directory);
}
