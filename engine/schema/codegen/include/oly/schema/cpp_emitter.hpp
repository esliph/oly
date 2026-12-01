#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "oly/schema/emitter.hpp"
#include "oly/schema/schema.hpp"

namespace oly::schema {
  // Includes the header of each plugin in `schema.plugins` and defines only the types of the game's namespace.
  std::string emitCppHeader(const Schema& schema);

  std::string emitCppDeclaration(const Schema& schema);

  std::string emitCppRegistry(const Schema& schema);

  // `oly::app::reflectionTable()`: a core::TypeDescriptor for every enum, struct, component, tag, resource, event and machine
  // scope tag, in the order of the table.
  std::string emitCppReflection(const Schema& schema);

  // The header of the last plugin of the schema: its types, its handles and the includes of the plugins whose types its
  // fields name; no declaration and no registry. Throws SchemaError when the schema has no plugin.
  std::string emitCppPluginHeader(const Schema& schema);

  // `target` is a directory: schema.generated.hpp, schema_declaration.generated.cpp, schema_reflection.generated.cpp and
  // schema_registry.generated.cpp.
  std::vector<EmittedFile> emitCpp(const Schema& schema, const std::filesystem::path& target);

  // `target` is the directory of the plugin's include path, `<root>/oly/<plugin>`: schema.generated.hpp.
  std::vector<EmittedFile> emitCppPlugin(const Schema& schema, const std::filesystem::path& target);
}
