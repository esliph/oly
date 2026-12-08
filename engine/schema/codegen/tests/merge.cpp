#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "oly/core/stable_id.hpp"
#include "oly/schema/cpp_emitter.hpp"
#include "oly/schema/schema.hpp"

namespace {
  const std::filesystem::path corpus = OLY_SCHEMA_CORPUS;

  const oly::schema::PluginSource counting{"counting", "counting.oly", "component Counter { value: u32 }\nevent Counted { value: u32 }\n"};

  const std::string gameSource = "component Position { x: f32, y: f32 }\nevent Hit { amount: f32 }\naction jump: button\nmachine game { menu }\n";

  std::string readText(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();

    return text.str();
  }

  std::vector<std::filesystem::path> entriesIn(const std::filesystem::path& directory) {
    std::vector<std::filesystem::path> entries;

    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(directory)) {
      entries.push_back(entry.path());
    }

    std::sort(entries.begin(), entries.end());
    return entries;
  }

  std::vector<std::string> usesOf(const std::string& source) {
    const std::string marker = "# uses:";
    std::vector<std::string> uses;

    if (source.rfind(marker, 0) == 0) {
      std::istringstream names(source.substr(marker.size(), source.find('\n') - marker.size()));
      std::string name;

      while (std::getline(names, name, ',')) {
        uses.push_back(name.substr(name.find_first_not_of(' ')));
      }
    }

    return uses;
  }

  // A corpus plugin file is "<order>-<plugin>.oly"; the order only sorts the files. Its first line may be "# uses: <plugin>[, <plugin>...]".
  oly::schema::PluginSource pluginSourceOf(const std::filesystem::path& file) {
    const std::string stem = file.stem().string();

    return {stem.substr(stem.find('-') + 1), file.filename().string(), readText(file), false, usesOf(readText(file))};
  }

  oly::core::StableId everyNameHashesTo42(std::string_view) {
    return 42;
  }

  oly::core::StableId everyNameHashesToZero(std::string_view) {
    return 0;
  }
}

TEST_CASE("plugin declarations come first: ComponentId order, event order") {
  const oly::schema::Schema schema = oly::schema::mergeSchemas({&counting, 1}, gameSource, "game.oly");

  REQUIRE(schema.types.size() == 2);
  CHECK(schema.types[0].name == "Counter");
  CHECK(schema.types[0].namespaceName == "counting");
  CHECK(schema.types[1].name == "Position");
  CHECK(schema.types[1].namespaceName == "game");
  REQUIRE(schema.events.size() == 2);
  CHECK(schema.events[0].name == "Counted");
  CHECK(schema.events[0].namespaceName == "counting");
  CHECK(schema.events[1].name == "Hit");
  REQUIRE(schema.plugins.size() == 1);
  CHECK(schema.plugins[0].name == "counting");
  CHECK_FALSE(schema.plugins[0].engine);
  CHECK(schema.fileName == "game.oly");
}

TEST_CASE("without plugins the merged schema equals parseSchema") {
  const oly::schema::Schema parsed = oly::schema::parseSchema(gameSource, "game.oly");

  const oly::schema::Schema merged = oly::schema::mergeSchemas({}, gameSource, "game.oly");

  CHECK(merged.types.size() == parsed.types.size());
  CHECK(merged.events.size() == parsed.events.size());
  CHECK(merged.actions.size() == parsed.actions.size());
  CHECK(merged.machines.size() == parsed.machines.size());
  CHECK(merged.plugins.empty());
}

TEST_CASE("a game type's qualified name is game::<Name>, a plugin type's <plugin>::<Name>, with no oly:: for an engine plugin") {
  const oly::schema::PluginSource engineCounting{"counting", "counting.oly", "component Counter { value: u32 }\n", true};

  const oly::schema::Schema schema = oly::schema::mergeSchemas({&engineCounting, 1}, "component Position { x: f32 }\n", "game.oly");

  CHECK(oly::schema::qualifiedName(schema.types[0].namespaceName, schema.types[0].name) == "counting::Counter");
  CHECK(oly::schema::qualifiedName(schema.types[1].namespaceName, schema.types[1].name) == "game::Position");
  REQUIRE(schema.plugins.size() == 1);
  CHECK(schema.plugins[0].engine);
}

TEST_CASE("the same name in a plugin and in the game merges") {
  CHECK_NOTHROW(oly::schema::mergeSchemas({&counting, 1}, "component Counter { value: u32 }\n", "game.oly"));
}

TEST_CASE("stable ids equal core::stableIdOf of the qualified name") {
  const oly::schema::Schema schema = oly::schema::mergeSchemas({&counting, 1}, gameSource, "game.oly");

  CHECK(schema.types[0].stableId == oly::core::stableIdOf("counting::Counter"));
  CHECK(schema.types[1].stableId == oly::core::stableIdOf("game::Position"));
  CHECK(schema.events[1].stableId == oly::core::stableIdOf("game::Hit"));
  CHECK(schema.actions[0].stableId == oly::core::stableIdOf("game::jump"));
  CHECK(schema.machines[0].stableId == oly::core::stableIdOf("game::game"));
  CHECK(schema.machines[0].states[0].stableId == oly::core::stableIdOf("game::menu"));
}

TEST_CASE("a struct of a dependency lays out inside the plugin that names it") {
  const oly::schema::PluginSource counting{"counting", "counting.oly", "struct Tally { hits: u32, last: entity }\n"};
  const oly::schema::PluginSource doubling{"doubling", "doubling.oly", "component Ledger { tallies: [counting::Tally; 2] }\n", false, {"counting"}};
  const oly::schema::PluginSource plugins[] = {counting, doubling};

  const oly::schema::Schema schema = oly::schema::mergeSchemas(plugins, "", "game.oly");

  REQUIRE(schema.types.size() == 1);
  CHECK(schema.types[0].fields[0].typeNamespace == "counting");
  CHECK(schema.types[0].layout.size == 24);
}

TEST_CASE("a reference qualified with the game's own namespace equals the unqualified one") {
  const std::string qualified = "struct ItemStack { id: u32, count: u16 }\ncomponent Inventory { slots: [game::ItemStack; 16] }\n";
  const std::string plain = "struct ItemStack { id: u32, count: u16 }\ncomponent Inventory { slots: [ItemStack; 16] }\n";

  const oly::schema::Schema qualifiedSchema = oly::schema::mergeSchemas({}, qualified, "game.oly");
  const oly::schema::Schema plainSchema = oly::schema::mergeSchemas({}, plain, "game.oly");

  REQUIRE(qualifiedSchema.types.size() == 1);
  CHECK(qualifiedSchema.types[0].fields[0].typeNamespace == "game");
  CHECK(qualifiedSchema.types[0].layout.size == plainSchema.types[0].layout.size);
  CHECK(oly::schema::emitCppHeader(qualifiedSchema) == oly::schema::emitCppHeader(plainSchema));
}

TEST_CASE("a plugin file may qualify a reference with its own namespace") {
  const oly::schema::PluginSource qualified{"counting", "counting.oly", "struct Tally { hits: u32 }\ncomponent Ledger { tally: counting::Tally }\n"};
  const oly::schema::PluginSource plain{"counting", "counting.oly", "struct Tally { hits: u32 }\ncomponent Ledger { tally: Tally }\n"};

  const oly::schema::Schema qualifiedSchema = oly::schema::mergeSchemas({&qualified, 1}, "", "game.oly");
  const oly::schema::Schema plainSchema = oly::schema::mergeSchemas({&plain, 1}, "", "game.oly");

  REQUIRE(qualifiedSchema.types.size() == 1);
  CHECK(qualifiedSchema.types[0].fields[0].typeNamespace == "counting");
  CHECK(qualifiedSchema.types[0].layout.size == plainSchema.types[0].layout.size);
  CHECK(oly::schema::emitCppPluginHeader(qualifiedSchema) == oly::schema::emitCppPluginHeader(plainSchema));
}

TEST_CASE("two structs with one stable id are refused, naming both") {
  CHECK_THROWS_WITH_AS(oly::schema::checkStableIds(oly::schema::parseSchema("struct A { x: f32 }\nenum B { a }\n", "game.oly"), &everyNameHashesTo42), "game.oly:1:1: \"game::A\" and \"game::B\" share the stable id 0x2a", oly::schema::SchemaError);
}

TEST_CASE("two qualified names with one stable id are refused, naming both") {
  const oly::schema::Schema schema = oly::schema::mergeSchemas({&counting, 1}, gameSource, "game.oly");

  CHECK_THROWS_WITH_AS(oly::schema::checkStableIds(schema, &everyNameHashesTo42), "game.oly:1:1: \"counting::Counter\" and \"game::Position\" share the stable id 0x2a", oly::schema::SchemaError);
}

TEST_CASE("a name whose stable id is 0 is refused") {
  const oly::schema::Schema schema = oly::schema::mergeSchemas({&counting, 1}, gameSource, "game.oly");

  CHECK_THROWS_WITH_AS(oly::schema::checkStableIds(schema, &everyNameHashesToZero), "game.oly:1:1: \"counting::Counter\" has the stable id 0, which means no id", oly::schema::SchemaError);
}

TEST_CASE("a plugin named game, app or oly is refused") {
  for (const char* reserved : {"game", "app", "oly"}) {
    const oly::schema::PluginSource plugin{reserved, "reserved.oly", "tag Marker\n"};

    CHECK_THROWS_AS(oly::schema::mergeSchemas({&plugin, 1}, "tag Player\n", "game.oly"), oly::schema::SchemaError);
  }
}

TEST_CASE("a plugin name outside [a-z][a-z0-9_]* is refused") {
  for (const char* name : {"Counting", "1counting", "count-ing", ""}) {
    const oly::schema::PluginSource plugin{name, "bad.oly", "tag Marker\n"};

    CHECK_THROWS_AS(oly::schema::mergeSchemas({&plugin, 1}, "tag Player\n", "game.oly"), oly::schema::SchemaError);
  }
}

TEST_CASE("two plugins with one name are refused") {
  const std::vector<oly::schema::PluginSource> plugins{counting, counting};

  CHECK_THROWS_AS(oly::schema::mergeSchemas(plugins, "tag Player\n", "game.oly"), oly::schema::SchemaError);
}

TEST_CASE("a plugin declares an action; its handle is in the plugin's namespace") {
  const oly::schema::PluginSource input{"input", "input.oly", "tag Pressed\naction jump: button\n"};

  const oly::schema::Schema schema = oly::schema::mergeSchemas({&input, 1}, "action go: button\n", "game.oly");

  REQUIRE(schema.actions.size() == 2);
  CHECK(schema.actions[0].namespaceName == "input");
  CHECK(schema.actions[0].stableId == oly::core::stableIdOf("input::jump"));
  CHECK(schema.actions[1].namespaceName == "game");
  CHECK(oly::schema::emitCppPluginHeader(schema).find("namespace input {\n  inline const oly::input::ButtonAction jump = oly::input::buttonAction(\"input::jump\");") != std::string::npos);
}

TEST_CASE("a plugin declares a machine; its handles are in the plugin's namespace") {
  const oly::schema::PluginSource modes{"modes", "modes.oly", "machine waves { intermission, assault }\n"};

  const oly::schema::Schema schema = oly::schema::mergeSchemas({&modes, 1}, "machine game { menu }\n", "game.oly");

  REQUIRE(schema.machines.size() == 2);
  CHECK(schema.machines[0].namespaceName == "modes");
  CHECK(schema.machines[1].namespaceName == "game");
  CHECK(oly::schema::emitCppPluginHeader(schema).find("inline const oly::app::Machine waves = oly::app::machineOf<Waves>();") != std::string::npos);
}

TEST_CASE("every merge corpus case matches the expectation of its game.oly") {
  const std::vector<std::filesystem::path> cases = entriesIn(corpus / "merge");
  REQUIRE(!cases.empty());

  for (const std::filesystem::path& folder : cases) {
    std::vector<oly::schema::PluginSource> plugins;

    for (const std::filesystem::path& file : entriesIn(folder)) {
      if (file.filename() != "game.oly") {
        plugins.push_back(pluginSourceOf(file));
      }
    }

    const std::string game = readText(folder / "game.oly");
    const std::string expectPrefix = "# expect: ";
    REQUIRE(game.rfind(expectPrefix, 0) == 0);
    const std::string expected = game.substr(expectPrefix.size(), game.find('\n') - expectPrefix.size());

    INFO(folder.filename().string());

    if (expected == "ok") {
      CHECK_NOTHROW(oly::schema::mergeSchemas(plugins, game, "game.oly"));
    } else {
      CHECK_THROWS_WITH_AS(oly::schema::mergeSchemas(plugins, game, "game.oly"), expected.c_str(), oly::schema::SchemaError);
    }
  }
}

TEST_CASE("--app merges the engine's file first: app::Clock leads the table, laid out with padding") {
  const oly::schema::AppSource app{"app.oly", readText(OLY_APP_SCHEMA)};

  const oly::schema::Schema schema = oly::schema::mergeSchemas({&counting, 1}, gameSource, "game.oly", app);

  REQUIRE(schema.structs.size() == 1);
  const oly::schema::Type& clock = schema.structs.front();
  CHECK(oly::schema::qualifiedName(clock.namespaceName, clock.name) == "app::Clock");
  CHECK(clock.layout.size == 24);
  CHECK(clock.layout.alignment == 8);
  CHECK(clock.hasPadding);
  REQUIRE(clock.fields.size() == 3);
  CHECK(clock.fields[0].name == "steps");
  CHECK(clock.fields[0].scalar == oly::schema::ScalarType::U64);
  CHECK(clock.fields[0].offset == 0);
  CHECK(clock.fields[1].name == "accumulator");
  CHECK(clock.fields[1].scalar == oly::schema::ScalarType::F64);
  CHECK(clock.fields[1].offset == 8);
  CHECK(clock.fields[2].name == "paused");
  CHECK(clock.fields[2].scalar == oly::schema::ScalarType::U8);
  CHECK(clock.fields[2].offset == 16);
  const std::string reflection = oly::schema::emitCppReflection(schema);
  CHECK(reflection.find("{\"app::Clock\"") < reflection.find("{\"counting::Counter\""));
  const std::string header = oly::schema::emitCppHeader(schema);
  CHECK(header.find("#include \"oly/app/schema.generated.hpp\"\n") != std::string::npos);
  CHECK(header.find("struct Clock") == std::string::npos);
}

TEST_CASE("with --app every file may name app's types, and a plugin named app is still refused") {
  const oly::schema::AppSource app{"app.oly", readText(OLY_APP_SCHEMA)};
  const oly::schema::PluginSource uses{"counting", "counting.oly", "component Held { clock: app::Clock }\n", true};
  const oly::schema::PluginSource impostor{"app", "impostor.oly", "tag T\n"};

  const oly::schema::Schema schema = oly::schema::mergeSchemas({&uses, 1}, "component Saved { clock: app::Clock }\n", "game.oly", app);

  REQUIRE(schema.types.size() == 2);
  CHECK(schema.types[0].fields[0].typeNamespace == "app");
  CHECK(schema.types[1].fields[0].typeNamespace == "app");
  CHECK(oly::schema::emitCppPluginHeader(schema).find("#include \"oly/app/schema.generated.hpp\"\n") != std::string::npos);
  CHECK_THROWS_WITH_AS(oly::schema::mergeSchemas({&impostor, 1}, "", "game.oly", app), "impostor.oly:1:1: plugin name \"app\" is reserved: game, app and oly belong to the engine and the game", oly::schema::SchemaError);
}

TEST_CASE("the game names a plugin's asset in a handle by its namespace") {
  const oly::schema::PluginSource railgun{"railgun", "railgun.oly", "asset Ammo\ncomponent Magazine { ammo: handle<Ammo> }\n"};

  const oly::schema::Schema schema = oly::schema::mergeSchemas({&railgun, 1}, "component Loadout { ammo: [handle<railgun::Ammo>; 2] }\n", "game.oly");

  REQUIRE(schema.assets.size() == 1);
  CHECK(schema.assets[0].namespaceName == "railgun");
  CHECK(schema.assets[0].stableId == oly::core::stableIdOf("railgun::Ammo"));
  const oly::schema::Field& ammo = schema.types.at(1).fields.at(0);
  CHECK(ammo.kind == oly::schema::FieldKind::Handle);
  CHECK(ammo.typeNamespace == "railgun");
  CHECK(ammo.typeName == "Ammo");
  CHECK(schema.types[1].layout.size == 16);
}

TEST_CASE("a handle to another namespace names an asset that namespace declares") {
  const oly::schema::PluginSource railgun{"railgun", "railgun.oly", "component Magazine { rounds: u32 }\n"};

  CHECK_THROWS_WITH_AS(oly::schema::mergeSchemas({&railgun, 1}, "component Loadout { ammo: handle<railgun::Ammo> }\n", "game.oly"), "game.oly:1:34: railgun has no asset Ammo", oly::schema::SchemaError);
  CHECK_THROWS_WITH_AS(oly::schema::mergeSchemas({&railgun, 1}, "component Loadout { ammo: handle<railgun::Magazine> }\n", "game.oly"), "game.oly:1:34: railgun has no asset Magazine", oly::schema::SchemaError);
}
