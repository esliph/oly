#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "oly/schema/emitter.hpp"
#include "oly/schema/schema.hpp"

namespace oly::schema {

  std::string emitCppHeader(const Schema& schema);

  std::string emitCppDeclaration(const Schema& schema);

  std::string emitCppRegistry(const Schema& schema);

  std::string emitCppReflection(const Schema& schema);

  // The header of the last plugin of the schema. Throws SchemaError when the schema has no plugin.
  std::string emitCppPluginHeader(const Schema& schema);

  // `target` is a directory.
  std::vector<EmittedFile> emitCpp(const Schema& schema, const std::filesystem::path& target);

  // `target` is the directory of the plugin's include path, `<root>/oly/<plugin>`.
  std::vector<EmittedFile> emitCppPlugin(const Schema& schema, const std::filesystem::path& target);

}
