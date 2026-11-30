#include <doctest/doctest.h>

#include <string>

#include "oly/core/stable_id.hpp"
#include "oly/schema/schema.hpp"

TEST_CASE("each declaration goes to its group, in source order") {
  const oly::schema::Schema schema = oly::schema::parseSchema(
    "machine game { menu, playing }\n"
    "action go: button\n"
    "component P { a: u8, b: f64 }\n"
    "event E { target: entity }\n"
    "tag T\n"
    "action aim: pointer\n",
    "test.oly");

  REQUIRE(schema.types.size() == 2);
  CHECK(schema.types[0].name == "P");
  CHECK(schema.types[1].kind == oly::schema::TypeKind::Tag);
  REQUIRE(schema.events.size() == 1);
  CHECK(schema.events[0].kind == oly::schema::TypeKind::Event);
  REQUIRE(schema.actions.size() == 2);
  CHECK(schema.actions[1].kind == oly::schema::ActionKind::Pointer);
  REQUIRE(schema.machines.size() == 1);
  REQUIRE(schema.machines[0].states.size() == 2);
  CHECK(schema.machines[0].states[1].name == "playing");
  CHECK(schema.fileName == "test.oly");
}

TEST_CASE("fields keep their order and get the layout") {
  const oly::schema::Schema schema = oly::schema::parseSchema("component P {\n  a: u8,\n  b: f64,\n  owner: entity,\n}\n", "test.oly");

  const oly::schema::Type& type = schema.types.at(0);

  REQUIRE(type.fields.size() == 3);
  CHECK(type.fields[2].name == "owner");
  CHECK(type.fields[2].type == oly::schema::ScalarType::Entity);
  CHECK(type.fields[2].offset == 16);
  CHECK(type.layout.size == 24);
  CHECK(type.layout.alignment == 8);
}

TEST_CASE("names and fields carry their source location") {
  const oly::schema::Schema schema = oly::schema::parseSchema("# comment\n  component P { a: u8 }\n", "test.oly");

  CHECK(schema.types.at(0).location.line == 2);
  CHECK(schema.types.at(0).location.column == 13);
  CHECK(schema.types.at(0).fields.at(0).location.column == 17);
}

TEST_CASE("an empty source is an empty schema") {
  const oly::schema::Schema schema = oly::schema::parseSchema("", "test.oly");

  CHECK(schema.types.empty());
}

TEST_CASE("carriage returns are whitespace") {
  CHECK(oly::schema::parseSchema("tag T\r\ntag U\r\n", "test.oly").types.size() == 2);
}

TEST_CASE("a game type's qualified name is game::<Name>") {
  const oly::schema::Schema schema = oly::schema::parseSchema("component P { a: u8 }\n", "test.oly");

  CHECK(schema.types.at(0).namespaceName == "game");
  CHECK(oly::schema::qualifiedName(schema.types.at(0).namespaceName, schema.types.at(0).name) == "game::P");
}

TEST_CASE("a plugin type's qualified name is <plugin>::<Name>") {
  const oly::schema::Schema schema = oly::schema::parseSchema("component P { a: u8 }\n", "counting.oly", "counting");

  CHECK(schema.types.at(0).namespaceName == "counting");
  CHECK(oly::schema::qualifiedName(schema.types.at(0).namespaceName, schema.types.at(0).name) == "counting::P");
}

TEST_CASE("stable ids equal core::stableIdOf of the qualified name") {
  const oly::schema::Schema schema = oly::schema::parseSchema("component P { a: u8 }\nevent E { v: u8 }\naction go: button\nmachine waves { menu, assault }\n", "test.oly", "counting");

  CHECK(schema.types.at(0).stableId == oly::core::stableIdOf("counting::P"));
  CHECK(schema.events.at(0).stableId == oly::core::stableIdOf("counting::E"));
  CHECK(schema.actions.at(0).stableId == oly::core::stableIdOf("counting::go"));
  CHECK(schema.machines.at(0).stableId == oly::core::stableIdOf("counting::waves"));
  CHECK(schema.machines.at(0).states.at(0).stableId == oly::core::stableIdOf("counting::menu"));
  CHECK(schema.machines.at(0).states.at(1).stableId == oly::core::stableIdOf("counting::assault"));
}

TEST_CASE("a machine lists its states in order") {
  const oly::schema::Schema schema = oly::schema::parseSchema("machine waves { intermission, assault, }\n", "test.oly");

  REQUIRE(schema.machines.size() == 1);
  CHECK(schema.machines[0].name == "waves");
  CHECK(oly::schema::machineTypeName(schema.machines[0].name) == "Waves");
  REQUIRE(schema.machines[0].states.size() == 2);
  CHECK(schema.machines[0].states[0].name == "intermission");
  CHECK(schema.machines[0].states[1].name == "assault");
}

TEST_CASE("a machine with no state is refused") {
  CHECK_THROWS_WITH_AS(oly::schema::parseSchema("machine waves { }\n", "test.oly"), "test.oly:1:9: machine waves has no state: a machine needs at least one", oly::schema::SchemaError);
}

TEST_CASE("33 states in one machine are refused") {
  std::string source = "machine many {\n";

  for (int index = 0; index < 33; ++index) {
    source += "  s" + std::to_string(index) + ",\n";
  }

  source += "}\n";

  CHECK_THROWS_WITH_AS(oly::schema::parseSchema(source, "test.oly"), "test.oly:34:3: machine many has 33 states; the maximum is 32", oly::schema::SchemaError);
}

TEST_CASE("a declared type named like a machine's type is refused") {
  CHECK_THROWS_WITH_AS(oly::schema::parseSchema("machine waves { a }\ncomponent Waves { a: u8 }\n", "test.oly"), "test.oly:2:11: repeated name \"Waves\"", oly::schema::SchemaError);
}
