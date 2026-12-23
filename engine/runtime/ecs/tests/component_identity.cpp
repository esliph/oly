#include <doctest/doctest.h>

#include <string_view>

#include "oly/core/identity.hpp"
#include "oly/core/stable_id.hpp"
#include "oly/ecs/component.hpp"

namespace identity_test {

  struct TestBody {
    float mass;
  };

  struct OtherBody {
    float mass;
  };

  struct WithoutIdentity {
    float value;
  };

}

namespace oly::core {

  template <>
  struct Identity<identity_test::TestBody> {
    static constexpr std::string_view qualifiedName = "test::Body";
  };

  template <>
  struct Identity<identity_test::OtherBody> {
    static constexpr std::string_view qualifiedName = "other::Body";
  };

}

TEST_CASE("a type with an identity registers its qualified name and stable id") {
  const auto id = oly::ecs::componentId<identity_test::TestBody>();

  const auto& info = oly::ecs::typeInfo(id);

  CHECK(info.name == "test::Body");
  CHECK(info.stableId == oly::core::stableIdOf("test::Body"));
}

TEST_CASE("two types with the same short name in two namespaces get two ComponentIds") {
  const auto first = oly::ecs::componentId<identity_test::TestBody>();
  const auto second = oly::ecs::componentId<identity_test::OtherBody>();

  CHECK(first != second);
  CHECK(oly::ecs::typeInfo(second).name == "other::Body");
}

TEST_CASE("findComponentId finds a registered type and not an unknown id") {
  const auto id = oly::ecs::componentId<identity_test::TestBody>();

  const auto found = oly::ecs::findComponentId(oly::core::stableIdOf("test::Body"));

  REQUIRE(found.has_value());
  CHECK(*found == id);

  CHECK_FALSE(oly::ecs::findComponentId(oly::core::stableIdOf("never::Registered")).has_value());
  CHECK_FALSE(oly::ecs::findComponentId(oly::core::NoStableId).has_value());
}

TEST_CASE("a type without an identity has NoStableId and its C++ name") {
  const auto& info = oly::ecs::typeInfo(oly::ecs::componentId<identity_test::WithoutIdentity>());

  CHECK(info.stableId == oly::core::NoStableId);
  CHECK(info.name == oly::core::typeName<identity_test::WithoutIdentity>());
}
