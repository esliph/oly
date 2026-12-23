#include "oly/schema/layout.hpp"

#include <doctest/doctest.h>

#include <string>
#include <vector>

namespace {

  std::vector<oly::schema::Field> fieldsOf(std::vector<oly::schema::ScalarType> types) {
    std::vector<oly::schema::Field> fields;

    for (const oly::schema::ScalarType type : types) {
      fields.push_back({"f" + std::to_string(fields.size()), oly::schema::FieldKind::Scalar, type});
    }

    return fields;
  }

  oly::schema::Layout layoutOf(std::vector<oly::schema::Field>& fields) {
    return oly::schema::computeLayout(fields, oly::schema::Schema{}, {}).value();
  }

  std::vector<uint32_t> offsetsOf(const std::vector<oly::schema::Field>& fields) {
    std::vector<uint32_t> offsets;

    for (const oly::schema::Field& field : fields) {
      offsets.push_back(field.offset);
    }

    return offsets;
  }

}

using oly::schema::ScalarType;

TEST_CASE("two f32 sit together, without padding") {
  std::vector<oly::schema::Field> fields = fieldsOf({ScalarType::F32, ScalarType::F32});

  const oly::schema::Layout layout = layoutOf(fields);

  CHECK(offsetsOf(fields) == std::vector<uint32_t>{0, 4});

  CHECK(layout.size == 8);
  CHECK(layout.alignment == 4);
}

TEST_CASE("padding before f32") {
  std::vector<oly::schema::Field> fields = fieldsOf({ScalarType::U8, ScalarType::F32});

  const oly::schema::Layout layout = layoutOf(fields);

  CHECK(offsetsOf(fields) == std::vector<uint32_t>{0, 4});

  CHECK(layout.size == 8);
}

TEST_CASE("f64 aligns the struct to 8") {
  std::vector<oly::schema::Field> fields = fieldsOf({ScalarType::F32, ScalarType::F64});

  const oly::schema::Layout layout = layoutOf(fields);

  CHECK(offsetsOf(fields) == std::vector<uint32_t>{0, 8});

  CHECK(layout.size == 16);
  CHECK(layout.alignment == 8);
}

TEST_CASE("u16 between u8 aligns the struct to 2") {
  std::vector<oly::schema::Field> fields = fieldsOf({ScalarType::U8, ScalarType::U16, ScalarType::U8});

  const oly::schema::Layout layout = layoutOf(fields);

  CHECK(offsetsOf(fields) == std::vector<uint32_t>{0, 2, 4});

  CHECK(layout.size == 6);
  CHECK(layout.alignment == 2);
}

TEST_CASE("entity has 8 bytes and alignment 4") {
  std::vector<oly::schema::Field> fields = fieldsOf({ScalarType::Entity, ScalarType::U8});

  const oly::schema::Layout layout = layoutOf(fields);

  CHECK(offsetsOf(fields) == std::vector<uint32_t>{0, 8});

  CHECK(layout.size == 12);
  CHECK(layout.alignment == 4);
}

TEST_CASE("u8, f64 and entity: 24 bytes, alignment 8") {
  std::vector<oly::schema::Field> fields = fieldsOf({ScalarType::U8, ScalarType::F64, ScalarType::Entity});

  const oly::schema::Layout layout = layoutOf(fields);

  CHECK(offsetsOf(fields) == std::vector<uint32_t>{0, 8, 16});

  CHECK(layout.size == 24);
  CHECK(layout.alignment == 8);
}

TEST_CASE("an array of a struct takes the struct's alignment and N times its size") {
  const oly::schema::Schema schema = oly::schema::parseSchema("struct S { item: u16, count: u16 }\ncomponent A { flag: u8, slots: [S; 16] }\n", "test.oly");
  const oly::schema::Type& component = schema.types[0];

  CHECK(component.fields[1].offset == 2);

  CHECK(component.layout.size == 66);
  CHECK(component.layout.alignment == 2);
}

TEST_CASE("u64 and i64 have 8 bytes and alignment 8") {
  const oly::schema::Schema schema = oly::schema::parseSchema("component A { a: u8, b: u64, c: i64 }\n", "test.oly");

  CHECK(schema.types[0].fields[1].offset == 8);

  CHECK(schema.types[0].layout.size == 24);
  CHECK(schema.types[0].layout.alignment == 8);
}

TEST_CASE("an enum takes the smallest unsigned storage that holds its values") {
  std::string threeHundredValues = "enum Wide {";

  for (int index = 0; index < 300; ++index) {
    threeHundredValues += (index == 0 ? " v" : ", v") + std::to_string(index);
  }

  const oly::schema::Schema schema = oly::schema::parseSchema("enum Small { a, b }\n" + threeHundredValues + " }\n", "test.oly");

  CHECK(schema.enums[0].storage == oly::schema::ScalarType::U8);

  CHECK(schema.enums[1].storage == oly::schema::ScalarType::U16);
  CHECK(schema.enums[1].layout.size == 2);
}

TEST_CASE("padding is recorded: inside a type and through a nested struct") {
  const oly::schema::Schema schema = oly::schema::parseSchema("struct Pair { small: u8, large: u32 }\nstruct Packed { a: u32, b: u32 }\ncomponent Holder { pair: Pair }\ncomponent Plain { packed: Packed }\n", "test.oly");

  CHECK(schema.structs[0].hasPadding);
  CHECK(schema.structs[0].fields[1].offset == 4);
  CHECK(schema.structs[0].layout.size == 8);

  CHECK_FALSE(schema.structs[1].hasPadding);

  CHECK(schema.types[0].hasPadding);
  CHECK_FALSE(schema.types[1].hasPadding);
}

TEST_CASE("a handle has 8 bytes and alignment 4") {
  std::vector<oly::schema::Field> fields = fieldsOf({ScalarType::U8, ScalarType::U8});
  fields[1].kind = oly::schema::FieldKind::Handle;
  fields[1].typeNamespace = "game";
  fields[1].typeName = "Atlas";

  const oly::schema::Layout layout = layoutOf(fields);

  CHECK(offsetsOf(fields) == std::vector<uint32_t>{0, 4});

  CHECK(layout.size == 12);
  CHECK(layout.alignment == 4);
}
