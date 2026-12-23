#include <doctest/doctest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/core/identity.hpp"
#include "oly/core/reflection.hpp"
#include "oly/math/random.hpp"

namespace {

  struct Dice {
    oly::math::Random random;
  };

  struct Flight {
    oly::math::Vector3 velocity;
  };

}

template <>
struct oly::core::Identity<Dice> {
  static constexpr std::string_view qualifiedName = "math_restore::Dice";
};

template <>
struct oly::core::Identity<Flight> {
  static constexpr std::string_view qualifiedName = "math_restore::Flight";
};

namespace {

  using oly::core::DescriptorKind;
  using oly::core::FieldDescriptor;
  using oly::core::FieldType;
  using oly::core::TypeDescriptor;

  // The part of the reflection table that this save needs, written by hand because a plugin test cannot be a game.
  constexpr FieldDescriptor clockFields[] = {
    {"steps", FieldType::U64, 0, 0, oly::core::NoStableId},
    {"accumulator", FieldType::F64, 8, 0, oly::core::NoStableId},
    {"paused", FieldType::U8, 16, 0, oly::core::NoStableId},
  };
  constexpr FieldDescriptor randomFields[] = {{"state", FieldType::U64, 0, 0, oly::core::NoStableId}};
  constexpr FieldDescriptor diceFields[] = {{"random", FieldType::Struct, 0, 0, oly::core::stableIdOf("math::Random")}};

  constexpr FieldDescriptor vector3Fields[] = {
    {"x", FieldType::F32, 0, 0, oly::core::NoStableId},
    {"y", FieldType::F32, 4, 0, oly::core::NoStableId},
    {"z", FieldType::F32, 8, 0, oly::core::NoStableId},
  };
  constexpr FieldDescriptor flightFields[] = {{"velocity", FieldType::Struct, 0, 0, oly::core::stableIdOf("math::Vector3")}};

  constexpr TypeDescriptor table[] = {
    {"app::Clock", oly::core::stableIdOf("app::Clock"), DescriptorKind::Struct, 24, 8, true, clockFields, {}},
    {"math::Random", oly::core::stableIdOf("math::Random"), DescriptorKind::Struct, 8, 8, false, randomFields, {}},
    {"math_restore::Dice", oly::core::stableIdOf("math_restore::Dice"), DescriptorKind::Resource, 8, 8, false, diceFields, {}},
    {"math::Vector3", oly::core::stableIdOf("math::Vector3"), DescriptorKind::Struct, 12, 4, false, vector3Fields, {}},
    {"math_restore::Flight", oly::core::stableIdOf("math_restore::Flight"), DescriptorKind::Component, 12, 4, false, flightFields, {}},
  };

  struct Rig {
    oly::ecs::World world;
    oly::app::Engine engine{world};

    Rig() {
      engine.declareReflection(table);
      world.insertResource(Dice{{42}});
    }

    std::vector<uint64_t> draw(int count) {
      std::vector<uint64_t> values;

      for (int index = 0; index < count; ++index) {
        values.push_back(oly::math::nextBits(world.resource<Dice>().random));
      }

      return values;
    }
  };

}

TEST_CASE("a restored math::Random continues the sequence of the saved one") {
  Rig original;

  original.draw(3);

  const std::vector<std::byte> save = original.engine.save();
  Rig restored;

  const oly::app::LoadReport report = restored.engine.restore(save);

  REQUIRE(report.refusal.empty());
  CHECK(restored.draw(5) == original.draw(5));
}

TEST_CASE("a restored component keeps the bits of its math::Vector3") {
  using Bits = std::array<uint32_t, 3>;

  constexpr oly::math::Vector3 Velocity{0.3f, -0.7f, 1.9f};
  Rig original;

  original.world.spawn(Flight{Velocity});

  const std::vector<std::byte> save = original.engine.save();
  Rig restored;

  const oly::app::LoadReport report = restored.engine.restore(save);

  REQUIRE(report.refusal.empty());

  std::vector<Bits> velocities;
  restored.world.query<const Flight>().each([&](const Flight& flight) { velocities.push_back(std::bit_cast<Bits>(flight.velocity)); });

  CHECK(velocities == std::vector<Bits>{std::bit_cast<Bits>(Velocity)});
}
