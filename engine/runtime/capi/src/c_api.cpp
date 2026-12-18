#include "oly/capi/c_api.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "handles.hpp"
#include "oly/app/machine.hpp"
#include "oly/app/schema.hpp"
#include "oly/capi/schema_registry.hpp"
#include "oly/capi/world.hpp"
#include "oly/core/assert.hpp"
#include "oly/core/reflection.hpp"
#include "oly/core/stable_id.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/ecs/entity.hpp"
#include "oly/ecs/query_by_id.hpp"

static_assert(sizeof(OlyEntity) == sizeof(oly::ecs::Entity) && alignof(OlyEntity) == alignof(oly::ecs::Entity),
              "OlyEntity must have the same layout as oly::ecs::Entity");

namespace oly::capi {
  namespace {
    oly::ecs::Entity entityOf(uint32_t index, uint32_t generation) {
      return oly::ecs::Entity{index, generation};
    }

    oly::ecs::QueryById& queryOf(OlyQuery* query) {
      return *reinterpret_cast<oly::ecs::QueryById*>(query);
    }

    oly::core::StableId stableIdOf(uint32_t low, uint32_t high) {
      return (static_cast<oly::core::StableId>(high) << 32) | low;
    }

    // The position of the entry with that stable id, which is its id in the Engine; OLY_UNRESOLVED when none has it.
    template <typename Entry>
    uint32_t indexOfStableId(std::span<const Entry> entries, oly::core::StableId stableId) {
      for (std::size_t index = 0; stableId != oly::core::NoStableId && index < entries.size(); ++index) {
        if (entries[index].stableId == stableId) {
          return static_cast<uint32_t>(index);
        }
      }

      return OLY_UNRESOLVED;
    }
  }

  oly::ecs::World& worldOf(OlyWorld* world) noexcept {
    return world->world;
  }
}

extern "C" {
OlyWorld* olyWorldCreate() {
  return new OlyWorld();
}

void olyWorldDestroy(OlyWorld* world) {
  delete world;
}

int32_t olyWorldCheckInvariants(OlyWorld* world, char* message, uint32_t capacity) {
  const auto invariants = oly::ecs::checkInvariants(world->world);

  if (!invariants && capacity > 0) {
    const std::string& why = invariants.error();
    const size_t length = std::min<size_t>(why.size(), capacity - 1);
    std::memcpy(message, why.data(), length);
    message[length] = '\0';
  }

  return invariants ? 1 : 0;
}

uint32_t olyResolveComponent(uint32_t stableIdLow, uint32_t stableIdHigh) {
  // A schema type registers on its first componentId<T>(), so every one is registered before the lookup.
  static_cast<void>(oly::capi::schemaComponentIds());

  const std::optional<oly::ecs::ComponentId> found = oly::ecs::findComponentId(oly::capi::stableIdOf(stableIdLow, stableIdHigh));

  return found.has_value() ? *found : OLY_UNRESOLVED;
}

uint32_t olyResolveEvent(uint32_t stableIdLow, uint32_t stableIdHigh) {
  return oly::capi::indexOfStableId(oly::capi::schemaEvents(), oly::capi::stableIdOf(stableIdLow, stableIdHigh));
}

uint32_t olyResolveAction(uint32_t stableIdLow, uint32_t stableIdHigh) {
  const oly::core::StableId stableId = oly::capi::stableIdOf(stableIdLow, stableIdHigh);

  for (const oly::capi::SchemaAction& action : oly::capi::schemaActions()) {
    if (stableId != oly::core::NoStableId && action.stableId == stableId) {
      return oly::input::resolveAction(stableId, action.name, action.kind);
    }
  }

  return OLY_UNRESOLVED;
}

uint32_t olyResolveMachine(uint32_t stableIdLow, uint32_t stableIdHigh) {
  // A machine registers on its first machineOf<M>(), so every one is registered before the lookup.
  static_cast<void>(oly::capi::schemaMachines());

  const std::optional<oly::app::Machine> found = oly::app::findMachine(oly::capi::stableIdOf(stableIdLow, stableIdHigh));

  return found.has_value() ? found->id : OLY_UNRESOLVED;
}

uint32_t olyResolveState(uint32_t stableIdLow, uint32_t stableIdHigh, uint32_t* machineOut) {
  static_cast<void>(oly::capi::schemaMachines());

  const std::optional<oly::app::State> found = oly::app::findState(oly::capi::stableIdOf(stableIdLow, stableIdHigh));

  if (!found.has_value()) {
    return OLY_UNRESOLVED;
  }

  *machineOut = found->machine;

  return found->index;
}

uint32_t olyMachineStateCount(uint32_t machine) {
  return oly::app::machineStateCount(oly::app::Machine{machine});
}

uint32_t olyComponentSize(uint32_t componentId) {
  return oly::ecs::typeInfo(componentId).size;
}

uint32_t olyComponentAlignment(uint32_t componentId) {
  return oly::ecs::typeInfo(componentId).alignment;
}

uint32_t olySchemaEventSize(uint32_t eventIndex) {
  return oly::capi::schemaEvents()[eventIndex].size;
}

uint32_t olySchemaEventAlignment(uint32_t eventIndex) {
  return oly::capi::schemaEvents()[eventIndex].alignment;
}

static_assert(OLY_ACTION_BUTTON == static_cast<uint32_t>(oly::input::ActionKind::Button) && OLY_ACTION_AXIS2D == static_cast<uint32_t>(oly::input::ActionKind::Axis2d) && OLY_ACTION_POINTER == static_cast<uint32_t>(oly::input::ActionKind::Pointer),
              "OLY_ACTION_* must match oly::input::ActionKind");

uint32_t olyActionKind(uint32_t action) {
  return static_cast<uint32_t>(oly::input::actionKind(action));
}

static_assert(OLY_DESCRIPTOR_COMPONENT == static_cast<uint32_t>(oly::core::DescriptorKind::Component) && OLY_DESCRIPTOR_TAG == static_cast<uint32_t>(oly::core::DescriptorKind::Tag) && OLY_DESCRIPTOR_EVENT == static_cast<uint32_t>(oly::core::DescriptorKind::Event) && OLY_DESCRIPTOR_STRUCT == static_cast<uint32_t>(oly::core::DescriptorKind::Struct) && OLY_DESCRIPTOR_ENUM == static_cast<uint32_t>(oly::core::DescriptorKind::Enum) && OLY_DESCRIPTOR_RESOURCE == static_cast<uint32_t>(oly::core::DescriptorKind::Resource) && OLY_DESCRIPTOR_ASSET == static_cast<uint32_t>(oly::core::DescriptorKind::Asset),
              "OLY_DESCRIPTOR_* must match oly::core::DescriptorKind");

static_assert(OLY_FIELD_F32 == static_cast<uint32_t>(oly::core::FieldType::F32) && OLY_FIELD_F64 == static_cast<uint32_t>(oly::core::FieldType::F64) && OLY_FIELD_I8 == static_cast<uint32_t>(oly::core::FieldType::I8) && OLY_FIELD_U8 == static_cast<uint32_t>(oly::core::FieldType::U8) && OLY_FIELD_I16 == static_cast<uint32_t>(oly::core::FieldType::I16) && OLY_FIELD_U16 == static_cast<uint32_t>(oly::core::FieldType::U16) && OLY_FIELD_I32 == static_cast<uint32_t>(oly::core::FieldType::I32) && OLY_FIELD_U32 == static_cast<uint32_t>(oly::core::FieldType::U32) && OLY_FIELD_I64 == static_cast<uint32_t>(oly::core::FieldType::I64) && OLY_FIELD_U64 == static_cast<uint32_t>(oly::core::FieldType::U64) && OLY_FIELD_ENTITY == static_cast<uint32_t>(oly::core::FieldType::Entity) && OLY_FIELD_STRUCT == static_cast<uint32_t>(oly::core::FieldType::Struct) && OLY_FIELD_ENUM == static_cast<uint32_t>(oly::core::FieldType::Enum) && OLY_FIELD_HANDLE == static_cast<uint32_t>(oly::core::FieldType::Handle),
              "OLY_FIELD_* must match oly::core::FieldType");

uint32_t olyReflectionCount() {
  return static_cast<uint32_t>(oly::app::reflectionTable().size());
}

uint32_t olyReflectionFind(uint32_t stableIdLow, uint32_t stableIdHigh) {
  const std::span<const oly::core::TypeDescriptor> table = oly::app::reflectionTable();
  const oly::core::TypeDescriptor* found = oly::core::findTypeDescriptor(table, oly::capi::stableIdOf(stableIdLow, stableIdHigh));

  return found == nullptr ? OLY_UNRESOLVED : static_cast<uint32_t>(found - table.data());
}

const char* olyReflectionName(uint32_t index) {
  return oly::app::reflectionTable()[index].qualifiedName.data();
}

uint32_t olyReflectionKind(uint32_t index) {
  return static_cast<uint32_t>(oly::app::reflectionTable()[index].kind);
}

uint32_t olyReflectionSize(uint32_t index) {
  return oly::app::reflectionTable()[index].size;
}

uint32_t olyReflectionAlignment(uint32_t index) {
  return oly::app::reflectionTable()[index].alignment;
}

uint32_t olyReflectionHasPadding(uint32_t index) {
  return oly::app::reflectionTable()[index].hasPadding ? 1 : 0;
}

uint32_t olyReflectionFieldCount(uint32_t index) {
  return static_cast<uint32_t>(oly::app::reflectionTable()[index].fields.size());
}

const char* olyReflectionFieldName(uint32_t index, uint32_t field) {
  return oly::app::reflectionTable()[index].fields[field].name.data();
}

void olyReflectionField(uint32_t index, uint32_t field, OlyFieldDescriptor* out) {
  const oly::core::FieldDescriptor& descriptor = oly::app::reflectionTable()[index].fields[field];

  out->type = static_cast<uint32_t>(descriptor.type);
  out->offset = descriptor.offset;
  out->arrayLength = descriptor.arrayLength;
  out->typeIdLow = static_cast<uint32_t>(descriptor.typeId & 0xffffffffu);
  out->typeIdHigh = static_cast<uint32_t>(descriptor.typeId >> 32);
}

uint32_t olyReflectionEnumValueCount(uint32_t index) {
  return static_cast<uint32_t>(oly::app::reflectionTable()[index].enumValues.size());
}

const char* olyReflectionEnumValueName(uint32_t index, uint32_t value) {
  return oly::app::reflectionTable()[index].enumValues[value].data();
}

void olyEntitySpawn(OlyWorld* world, OlyEntity* out) {
  const oly::ecs::Entity entity = world->world.spawn();
  out->index = entity.index;
  out->generation = entity.generation;
}

void olyEntityDestroy(OlyWorld* world, uint32_t index, uint32_t generation) {
  world->world.destroy(oly::capi::entityOf(index, generation));
}

int32_t olyEntityIsAlive(OlyWorld* world, uint32_t index, uint32_t generation) {
  return world->world.isAlive(oly::capi::entityOf(index, generation)) ? 1 : 0;
}

void olyComponentAdd(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId, void* value) {
  world->world.addById(oly::capi::entityOf(index, generation), componentId, value);
}

void olyComponentRemove(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId) {
  world->world.removeById(oly::capi::entityOf(index, generation), componentId);
}

int32_t olyComponentHas(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId) {
  return world->world.hasById(oly::capi::entityOf(index, generation), componentId) ? 1 : 0;
}

void* olyComponentGet(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId) {
  return world->world.tryGetById(oly::capi::entityOf(index, generation), componentId);
}

const void* olyComponentGetConst(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId) {
  return std::as_const(world->world).tryGetById(oly::capi::entityOf(index, generation), componentId);
}

OlyQuery* olyQueryCreate(OlyWorld* world, const uint32_t* componentIds, uint32_t readCount, uint32_t writeCount, uint32_t withCount, uint32_t withoutCount) {
  oly::ecs::QueryByIdSpec spec;
  const uint32_t* cursor = componentIds;
  spec.read.assign(cursor, cursor + readCount);
  cursor += readCount;
  spec.write.assign(cursor, cursor + writeCount);
  cursor += writeCount;
  spec.with.assign(cursor, cursor + withCount);
  cursor += withCount;
  spec.without.assign(cursor, cursor + withoutCount);

  return reinterpret_cast<OlyQuery*>(&world->world.queryById(spec));
}

OlyIteration* olyQueryBegin(OlyWorld* world, OlyQuery* query, uint32_t* outBlockCount, const uintptr_t** outDescriptors) {
  if (world->activeIterations == world->iterationSlots.size()) {
    world->iterationSlots.push_back(std::make_unique<OlyIteration>());
  }

  OlyIteration* slot = world->iterationSlots[world->activeIterations].get();
  slot->iteration.emplace(oly::capi::queryOf(query).iterate());
  ++world->activeIterations;

  *outBlockCount = slot->iteration->blockCount();
  *outDescriptors = slot->iteration->descriptors().data();
  return slot;
}

void olyQueryEnd(OlyWorld* world, OlyIteration* iteration) {
  OLY_ASSERT(world->activeIterations > 0 && world->iterationSlots[world->activeIterations - 1].get() == iteration,
             "olyQueryEnd: iteration ended out of order");

  iteration->iteration.reset();
  --world->activeIterations;
}
}
