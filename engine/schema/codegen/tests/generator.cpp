#include "oly/schema/generator.hpp"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "oly/schema/cpp_emitter.hpp"

namespace {
  std::filesystem::path freshDirectory(std::string_view name) {
    const std::filesystem::path directory = std::filesystem::temp_directory_path() / "oly_schema_generator" / name;
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);

    return directory;
  }

  void writeText(const std::filesystem::path& path, std::string_view text) {
    std::ofstream file(path, std::ios::binary);
    file << text;
  }

  std::string readText(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();

    return text.str();
  }

  int run(const std::vector<std::string>& arguments, std::ostream& errors) {
    const std::vector<std::string_view> views(arguments.begin(), arguments.end());

    return oly::schema::runGenerator(views, errors);
  }
}

TEST_CASE("--emit cpp writes the header, the declaration, the reflection table and the registry into the target directory") {
  const std::filesystem::path directory = freshDirectory("emit_cpp");
  writeText(directory / "game.oly", "component P { a: u8 }\n");
  std::ostringstream errors;

  const int exitCode = run({(directory / "game.oly").string(), "--emit", "cpp=" + (directory / "out").string()}, errors);

  const oly::schema::Schema schema = oly::schema::parseSchema("component P { a: u8 }\n", "game.oly");
  CHECK(exitCode == 0);
  CHECK(errors.str().empty());
  CHECK(readText(directory / "out" / "schema.generated.hpp") == oly::schema::emitCppHeader(schema));
  CHECK(readText(directory / "out" / "schema_declaration.generated.cpp") == oly::schema::emitCppDeclaration(schema));
  CHECK(readText(directory / "out" / "schema_reflection.generated.cpp") == oly::schema::emitCppReflection(schema));
  CHECK(readText(directory / "out" / "schema_registry.generated.cpp") == oly::schema::emitCppRegistry(schema));
}

TEST_CASE("a schema error is reported with the path as given and nothing is written") {
  const std::filesystem::path directory = freshDirectory("schema_error");
  const std::string input = (directory / "game.oly").string();
  writeText(directory / "game.oly", "component a { x: f32 }\n");
  std::ostringstream errors;

  const int exitCode = run({input, "--emit", "cpp=" + (directory / "out").string()}, errors);

  CHECK(exitCode == 1);
  CHECK(errors.str() == input + ":1:11: invalid type name \"a\": use PascalCase ([A-Z][A-Za-z0-9]*)\n");
  CHECK(!std::filesystem::exists(directory / "out"));
}

TEST_CASE("an unknown emitter names the available ones and nothing is written") {
  const std::filesystem::path directory = freshDirectory("unknown_emitter");
  writeText(directory / "game.oly", "tag T\n");
  std::ostringstream errors;

  const int exitCode = run({(directory / "game.oly").string(), "--emit", "cpp=" + (directory / "out").string(), "--emit", "nope=x"}, errors);

  CHECK(exitCode == 1);
  CHECK(errors.str() == "unknown emitter \"nope\"; available: cpp, cpp-plugin\n");
  CHECK(!std::filesystem::exists(directory / "out"));
}

TEST_CASE("usage errors: no input, no --emit, --emit without a value or without =") {
  for (const std::vector<std::string>& arguments : std::vector<std::vector<std::string>>{{}, {"game.oly"}, {"game.oly", "--emit"}, {"game.oly", "--emit", "cpp"}}) {
    std::ostringstream errors;

    CHECK(run(arguments, errors) == 1);
    CHECK(errors.str().rfind("usage: oly-schema [<game.oly>] [--app <file.oly>] [--plugin <name>=<file.oly> ...] [--engine-plugin <name>=<file.oly> ...] [--uses <name>=<name>[,<name>...] ...] --emit <emitter>=<target>", 0) == 0);
  }
}

TEST_CASE("an unreadable input is reported") {
  std::ostringstream errors;

  CHECK(run({"missing.oly", "--emit", "cpp=out"}, errors) == 1);
  CHECK(errors.str() == "cannot read missing.oly\n");
}

TEST_CASE("cpp-plugin writes only the plugin types") {
  const std::filesystem::path directory = freshDirectory("emit_cpp_plugin");
  writeText(directory / "counting.oly", "component Counter { value: u32 }\n");
  std::ostringstream errors;

  const int exitCode = run({"--engine-plugin", "counting=" + (directory / "counting.oly").string(), "--emit", "cpp-plugin=" + (directory / "oly" / "counting").string()}, errors);

  const oly::schema::PluginSource counting{"counting", (directory / "counting.oly").string(), "component Counter { value: u32 }\n", true};
  CHECK(exitCode == 0);
  CHECK(errors.str().empty());
  CHECK(readText(directory / "oly" / "counting" / "schema.generated.hpp") == oly::schema::emitCppPluginHeader(oly::schema::mergeSchemas({&counting, 1}, "", "")));
  CHECK(!std::filesystem::exists(directory / "oly" / "counting" / "schema_declaration.generated.cpp"));
  CHECK(!std::filesystem::exists(directory / "oly" / "counting" / "schema_registry.generated.cpp"));
}

TEST_CASE("cpp-plugin emits the handle of an action in the plugin file") {
  const std::filesystem::path directory = freshDirectory("emit_cpp_plugin_action");
  const std::string input = (directory / "input.oly").string();
  writeText(directory / "input.oly", "action jump: button\n");
  std::ostringstream errors;

  const int exitCode = run({"--plugin", "input=" + input, "--emit", "cpp-plugin=" + (directory / "out").string()}, errors);

  CHECK(exitCode == 0);
  CHECK(errors.str().empty());
  CHECK(readText(directory / "out" / "schema.generated.hpp").find("inline const oly::input::ButtonAction jump = oly::input::buttonAction(\"input::jump\");") != std::string::npos);
}

TEST_CASE("--plugin is accepted before and after --emit, and a malformed --plugin prints the usage") {
  const std::filesystem::path directory = freshDirectory("plugin_argument");
  writeText(directory / "counting.oly", "component Counter { value: u32 }\n");
  writeText(directory / "game.oly", "component Position { x: f32 }\n");
  const std::string game = (directory / "game.oly").string();
  const std::string plugin = "counting=" + (directory / "counting.oly").string();
  const oly::schema::PluginSource counting{"counting", (directory / "counting.oly").string(), "component Counter { value: u32 }\n"};
  const std::string expected = oly::schema::emitCppRegistry(oly::schema::mergeSchemas({&counting, 1}, "component Position { x: f32 }\n", game));

  for (const std::vector<std::string>& arguments : std::vector<std::vector<std::string>>{
         {game, "--plugin", plugin, "--emit", "cpp=" + (directory / "before").string()},
         {game, "--emit", "cpp=" + (directory / "after").string(), "--plugin", plugin}}) {
    std::ostringstream errors;

    CHECK(run(arguments, errors) == 0);
    CHECK(errors.str().empty());
  }

  CHECK(readText(directory / "before" / "schema_registry.generated.cpp") == expected);
  CHECK(readText(directory / "after" / "schema_registry.generated.cpp") == expected);

  for (const std::vector<std::string>& arguments : std::vector<std::vector<std::string>>{
         {game, "--plugin", "--emit", "cpp=out"}, {game, "--plugin", "counting", "--emit", "cpp=out"}, {game, "--plugin", "=x.oly", "--emit", "cpp=out"}, {game, "--emit", "cpp=out", "--plugin"}}) {
    std::ostringstream errors;

    CHECK(run(arguments, errors) == 1);
    CHECK(errors.str().rfind("usage: oly-schema [<game.oly>] [--app <file.oly>] [--plugin <name>=<file.oly> ...] [--engine-plugin <name>=<file.oly> ...] [--uses <name>=<name>[,<name>...] ...] --emit <emitter>=<target>", 0) == 0);
  }
}

TEST_CASE("an unreadable plugin file is reported and nothing is written") {
  const std::filesystem::path directory = freshDirectory("plugin_unreadable");
  writeText(directory / "game.oly", "tag Player\n");
  std::ostringstream errors;

  const int exitCode = run({(directory / "game.oly").string(), "--plugin", "counting=missing.oly", "--emit", "cpp=" + (directory / "out").string()}, errors);

  CHECK(exitCode == 1);
  CHECK(errors.str() == "cannot read missing.oly\n");
  CHECK(!std::filesystem::exists(directory / "out"));
}

TEST_CASE("--engine-plugin and --plugin keep their interleaved order") {
  const std::filesystem::path directory = freshDirectory("interleaved_plugins");
  writeText(directory / "counting.oly", "component Counter { value: u32 }\n");
  writeText(directory / "doubling.oly", "component Doubled { value: u32 }\n");
  writeText(directory / "game.oly", "component Position { x: f32 }\n");
  std::ostringstream errors;

  const int exitCode = run({(directory / "game.oly").string(), "--plugin", "counting=" + (directory / "counting.oly").string(), "--engine-plugin", "doubling=" + (directory / "doubling.oly").string(), "--emit", "cpp=" + (directory / "out").string()}, errors);

  CHECK(exitCode == 0);
  CHECK(errors.str().empty());
  const std::string header = readText(directory / "out" / "schema.generated.hpp");
  const std::size_t publicInclude = header.find("#include \"counting/schema.generated.hpp\"");
  const std::size_t engineInclude = header.find("#include \"oly/doubling/schema.generated.hpp\"");
  REQUIRE(publicInclude != std::string::npos);
  REQUIRE(engineInclude != std::string::npos);
  CHECK(publicInclude < engineInclude);
  const std::string registry = readText(directory / "out" / "schema_registry.generated.cpp");
  CHECK(registry.find("::counting::Counter") < registry.find("::oly::doubling::Doubled"));
}

TEST_CASE("with no game file, cpp-plugin emits the last plugin's header") {
  const std::filesystem::path directory = freshDirectory("no_game_file");
  writeText(directory / "counting.oly", "component Counter { value: u32 }\n");
  writeText(directory / "doubling.oly", "component Doubled { value: u32 }\n");
  std::ostringstream errors;

  const int exitCode = run({"--engine-plugin", "counting=" + (directory / "counting.oly").string(), "--engine-plugin", "doubling=" + (directory / "doubling.oly").string(), "--emit", "cpp-plugin=" + (directory / "out").string()}, errors);

  CHECK(exitCode == 0);
  CHECK(errors.str().empty());
  const std::string header = readText(directory / "out" / "schema.generated.hpp");
  CHECK(header.find("struct Doubled") != std::string::npos);
  CHECK(header.find("struct Counter") == std::string::npos);
}

TEST_CASE("--uses lets a plugin's file name the types of the plugin it uses") {
  const std::filesystem::path directory = freshDirectory("uses");
  writeText(directory / "counting.oly", "struct Tally { hits: u32 }\n");
  writeText(directory / "doubling.oly", "component Ledger { tally: counting::Tally }\n");
  const std::string counting = "counting=" + (directory / "counting.oly").string();
  const std::string doubling = "doubling=" + (directory / "doubling.oly").string();
  std::ostringstream withUses;
  std::ostringstream withoutUses;

  const int exitWithUses = run({"--plugin", counting, "--plugin", doubling, "--uses", "doubling=counting", "--emit", "cpp-plugin=" + (directory / "out").string()}, withUses);
  const int exitWithoutUses = run({"--plugin", counting, "--plugin", doubling, "--emit", "cpp-plugin=" + (directory / "without").string()}, withoutUses);

  CHECK(exitWithUses == 0);
  CHECK(withUses.str().empty());
  CHECK(std::filesystem::exists(directory / "out" / "schema.generated.hpp"));
  CHECK(exitWithoutUses == 1);
  CHECK(withoutUses.str().find("field tally in Ledger names namespace counting, which this file cannot see") != std::string::npos);
  CHECK_FALSE(std::filesystem::exists(directory / "without"));
}

TEST_CASE("--uses naming a plugin that no --plugin gives is reported and nothing is written") {
  const std::filesystem::path directory = freshDirectory("uses_ghost");
  writeText(directory / "counting.oly", "struct Tally { hits: u32 }\n");
  std::ostringstream errors;

  const int exitCode = run({"--plugin", "counting=" + (directory / "counting.oly").string(), "--uses", "ghost=counting", "--emit", "cpp-plugin=" + (directory / "out").string()}, errors);

  CHECK(exitCode == 1);
  CHECK(errors.str() == "--uses names plugin ghost, which no --plugin or --engine-plugin gives\n");
  CHECK_FALSE(std::filesystem::exists(directory / "out"));
}

TEST_CASE("--uses without = prints the usage") {
  std::ostringstream errors;

  const int exitCode = run({"--uses", "doubling", "--emit", "cpp=out"}, errors);

  CHECK(exitCode == 1);
  CHECK(errors.str().rfind("usage:", 0) == 0);
}

TEST_CASE("--app alone writes the engine's header, and a game merged with it lists app's types first") {
  const std::filesystem::path directory = freshDirectory("app_argument");
  writeText(directory / "app.oly", "struct Clock { steps: u64 }\n");
  writeText(directory / "game.oly", "component Position { x: f32 }\n");
  const std::string app = (directory / "app.oly").string();
  const std::string game = (directory / "game.oly").string();
  std::ostringstream errors;

  const int headerCode = run({"--app", app, "--emit", "cpp-plugin=" + (directory / "app").string()}, errors);
  const int gameCode = run({game, "--app", app, "--emit", "cpp=" + (directory / "game").string()}, errors);

  CHECK(headerCode == 0);
  CHECK(gameCode == 0);
  CHECK(errors.str().empty());
  CHECK(readText(directory / "app" / "schema.generated.hpp").find("namespace oly::app {\n  struct Clock {") != std::string::npos);
  const std::string reflection = readText(directory / "game" / "schema_reflection.generated.cpp");
  CHECK(reflection.find("{\"app::Clock\"") < reflection.find("{\"game::Position\""));
}

TEST_CASE("--app twice prints the usage, and an unreadable --app file is reported") {
  std::ostringstream usageErrors;
  std::ostringstream readErrors;

  const int usageCode = run({"--app", "a.oly", "--app", "b.oly", "--emit", "cpp=out"}, usageErrors);
  const int readCode = run({"--app", "missing.oly", "--emit", "cpp=out"}, readErrors);

  CHECK(usageCode == 1);
  CHECK(usageErrors.str().rfind("usage: oly-schema", 0) == 0);
  CHECK(readCode == 1);
  CHECK(readErrors.str() == "cannot read missing.oly\n");
}
