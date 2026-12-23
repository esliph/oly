#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include "oly/app/schema.generated.hpp"
#include "oly/core/reflection.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/physics2d/schema.generated.hpp"
#include "oly/shapes2d/schema.generated.hpp"

// The part of the reflection table that a save of these tests needs, written by hand because a plugin test cannot be a game.
namespace reflection_table {

  using oly::core::DescriptorKind;
  using oly::core::FieldDescriptor;
  using oly::core::FieldType;
  using oly::core::TypeDescriptor;

  constexpr FieldDescriptor scalar(std::string_view name, FieldType type, uint32_t offset) {
    return FieldDescriptor{name, type, offset, 0, oly::core::NoStableId};
  }

  template <class T>
  constexpr TypeDescriptor describe(std::string_view name, DescriptorKind kind, std::span<const FieldDescriptor> fields, bool hasPadding = false) {
    const bool sizeless = kind == DescriptorKind::Tag;
    return TypeDescriptor{name, oly::core::stableIdOf(name), kind, sizeless ? 0u : static_cast<uint32_t>(sizeof(T)), static_cast<uint32_t>(alignof(T)), hasPadding, fields, {}};
  }

  inline constexpr FieldDescriptor clock[] = {scalar("steps", FieldType::U64, 0), scalar("accumulator", FieldType::F64, 8), scalar("paused", FieldType::U8, 16)};
  inline constexpr FieldDescriptor position[] = {scalar("x", FieldType::F32, 0), scalar("y", FieldType::F32, 4)};
  inline constexpr FieldDescriptor rotation[] = {scalar("angle", FieldType::F32, 0)};
  inline constexpr FieldDescriptor worldTransform[] = {scalar("x", FieldType::F32, 0), scalar("y", FieldType::F32, 4), scalar("angle", FieldType::F32, 8), scalar("scaleX", FieldType::F32, 12), scalar("scaleY", FieldType::F32, 16)};
  inline constexpr FieldDescriptor circle[] = {scalar("radius", FieldType::F32, 0)};
  inline constexpr FieldDescriptor circleShape[] = {{"circle", FieldType::Struct, 0, 0, oly::core::stableIdOf("shapes2d::Circle")}};
  inline constexpr FieldDescriptor body[] = {scalar("velocityX", FieldType::F32, 0), scalar("velocityY", FieldType::F32, 4)};
  inline constexpr FieldDescriptor collider[] = {scalar("layer", FieldType::U32, 0), scalar("mask", FieldType::U32, 4)};
  inline constexpr FieldDescriptor colliderSettings[] = {scalar("cellSize", FieldType::F32, 0), scalar("penetrationSlop", FieldType::F32, 4)};

  inline constexpr TypeDescriptor table[] = {
    describe<oly::app::Clock>("app::Clock", DescriptorKind::Struct, clock, true),
    describe<oly::essentials2d::Position>("essentials2d::Position", DescriptorKind::Component, position),
    describe<oly::essentials2d::Rotation>("essentials2d::Rotation", DescriptorKind::Component, rotation),
    describe<oly::essentials2d::WorldTransform>("essentials2d::WorldTransform", DescriptorKind::Component, worldTransform),
    describe<oly::shapes2d::Circle>("shapes2d::Circle", DescriptorKind::Struct, circle),
    describe<oly::shapes2d::CircleShape>("shapes2d::CircleShape", DescriptorKind::Component, circleShape),
    describe<oly::physics2d::Body>("physics2d::Body", DescriptorKind::Component, body),
    describe<oly::physics2d::Collider>("physics2d::Collider", DescriptorKind::Component, collider),
    describe<oly::physics2d::Sensor>("physics2d::Sensor", DescriptorKind::Tag, {}),
    describe<oly::physics2d::ColliderSettings>("physics2d::ColliderSettings", DescriptorKind::Resource, colliderSettings),
  };

}
