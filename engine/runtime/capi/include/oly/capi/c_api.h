#pragma once

#include <stdint.h>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#define OLY_API EMSCRIPTEN_KEEPALIVE
#elif defined(_WIN32)
#define OLY_API __declspec(dllexport)
#else
#define OLY_API __attribute__((visibility("default")))
#endif

typedef struct OlyWorld OlyWorld;
typedef struct OlyQuery OlyQuery; // opaque: it is an oly::ecs::QueryById*
typedef struct OlyIteration OlyIteration; // opaque: occupies a slot of the OlyWorld iteration stack

typedef struct OlyEntity {
  uint32_t index;
  uint32_t generation;
} OlyEntity;

#ifdef __cplusplus
extern "C" {
#endif

OLY_API OlyWorld* olyWorldCreate(void);
OLY_API void olyWorldDestroy(OlyWorld* world);
// 1 if ok; 0 with the reason truncated into `message` (NUL-terminated). With capacity 0, `message` is not written.
OLY_API int32_t olyWorldCheckInvariants(OlyWorld* world, char* message, uint32_t capacity);

#define OLY_UNRESOLVED 0xFFFFFFFFu

// A client names a declaration by the stable id of its qualified name, which crosses as two halves. Each call returns
// OLY_UNRESOLVED when the module has no such declaration, so a client may import fewer namespaces than the module holds.
OLY_API uint32_t olyResolveComponent(uint32_t stableIdLow, uint32_t stableIdHigh); // a ComponentId
// The event's index in the schema, which is also its event type in the Engine (olyEngineEmit, olyEngineAdd*Handler).
OLY_API uint32_t olyResolveEvent(uint32_t stableIdLow, uint32_t stableIdHigh);
// The action's per-process ActionId (from 1, not its position in the schema).
OLY_API uint32_t olyResolveAction(uint32_t stableIdLow, uint32_t stableIdHigh);
// A MachineId: per process, from 1.
OLY_API uint32_t olyResolveMachine(uint32_t stableIdLow, uint32_t stableIdHigh);
// The index of the state in its machine; `machineOut` receives the MachineId (left unchanged when unresolved).
OLY_API uint32_t olyResolveState(uint32_t stableIdLow, uint32_t stableIdHigh, uint32_t* machineOut);
// machine is what olyResolveMachine returned, unchecked.
OLY_API uint32_t olyMachineStateCount(uint32_t machine);

OLY_API uint32_t olyComponentSize(uint32_t componentId); // 0 for tag
OLY_API uint32_t olyComponentAlignment(uint32_t componentId);
// eventIndex is what olyResolveEvent returned, unchecked.
OLY_API uint32_t olySchemaEventSize(uint32_t eventIndex);
OLY_API uint32_t olySchemaEventAlignment(uint32_t eventIndex);

#define OLY_ACTION_BUTTON 0u
#define OLY_ACTION_AXIS2D 1u
#define OLY_ACTION_POINTER 2u
// action is what olyResolveAction returned, unchecked.
OLY_API uint32_t olyActionKind(uint32_t action);

#define OLY_DESCRIPTOR_COMPONENT 0u
#define OLY_DESCRIPTOR_TAG 1u
#define OLY_DESCRIPTOR_EVENT 2u
#define OLY_DESCRIPTOR_STRUCT 3u
#define OLY_DESCRIPTOR_ENUM 4u
#define OLY_DESCRIPTOR_RESOURCE 5u
#define OLY_DESCRIPTOR_ASSET 6u

#define OLY_FIELD_F32 0u
#define OLY_FIELD_F64 1u
#define OLY_FIELD_I8 2u
#define OLY_FIELD_U8 3u
#define OLY_FIELD_I16 4u
#define OLY_FIELD_U16 5u
#define OLY_FIELD_I32 6u
#define OLY_FIELD_U32 7u
#define OLY_FIELD_I64 8u
#define OLY_FIELD_U64 9u
#define OLY_FIELD_ENTITY 10u
#define OLY_FIELD_STRUCT 11u
#define OLY_FIELD_ENUM 12u
// An asset handle: 8 bytes (slot and generation), alignment 4. The C API does not read or write it.
#define OLY_FIELD_HANDLE 13u

// One field of a type of the reflection table: `type` is an OLY_FIELD_*, `arrayLength` is 0 when the field is not an array,
// and the type id (two halves) is the stable id of the struct, enum or handle's asset of the field or of its elements, 0
// otherwise.
typedef struct OlyFieldDescriptor {
  uint32_t type;
  uint32_t offset;
  uint32_t arrayLength;
  uint32_t typeIdLow;
  uint32_t typeIdHigh;
} OlyFieldDescriptor;

OLY_API uint32_t olyReflectionCount(void);
// The index of the type with that stable id in the reflection table, or OLY_UNRESOLVED.
OLY_API uint32_t olyReflectionFind(uint32_t stableIdLow, uint32_t stableIdHigh);
// index is what olyReflectionFind returned, or below olyReflectionCount(), unchecked. A name is NUL-terminated and lives as long
// as the module.
OLY_API const char* olyReflectionName(uint32_t index);
// An OLY_DESCRIPTOR_*.
OLY_API uint32_t olyReflectionKind(uint32_t index);
OLY_API uint32_t olyReflectionSize(uint32_t index);
OLY_API uint32_t olyReflectionAlignment(uint32_t index);
// 1 when the type has padding bytes, which are not data: its fields fill less than its size, or a struct it holds has padding.
OLY_API uint32_t olyReflectionHasPadding(uint32_t index);
OLY_API uint32_t olyReflectionFieldCount(uint32_t index);
// field is below olyReflectionFieldCount(index), unchecked.
OLY_API const char* olyReflectionFieldName(uint32_t index, uint32_t field);
OLY_API void olyReflectionField(uint32_t index, uint32_t field, OlyFieldDescriptor* out);
OLY_API uint32_t olyReflectionEnumValueCount(uint32_t index);
// value is below olyReflectionEnumValueCount(index), unchecked.
OLY_API const char* olyReflectionEnumValueName(uint32_t index, uint32_t value);

// Structural changes (spawn, destroy, add, remove) require no open iteration; destroy, add and remove
// also require an alive entity (OLY_ASSERT). Any structural change invalidates the pointers from
// olyComponentGet; only (index, generation) is a stable handle.
OLY_API void olyEntitySpawn(OlyWorld* world, OlyEntity* out);
OLY_API void olyEntityDestroy(OlyWorld* world, uint32_t index, uint32_t generation);
OLY_API int32_t olyEntityIsAlive(OlyWorld* world, uint32_t index, uint32_t generation);

// Moves the value from `value` (olyComponentSize(componentId) bytes); if the entity already has the component, replaces it.
// For a tag, `value` is ignored and may be NULL.
OLY_API void olyComponentAdd(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId, void* value);
OLY_API void olyComponentRemove(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId);
OLY_API int32_t olyComponentHas(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId);
// NULL if the entity is dead, the component is absent or is a tag. The component counts as changed (it is marked with the
// World's change tick), whether or not the caller writes through the pointer.
OLY_API void* olyComponentGet(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId);
// Same as olyComponentGet, for a caller that only reads: the component is not marked as changed. The caller must not write
// through the pointer.
OLY_API const void* olyComponentGetConst(OlyWorld* world, uint32_t index, uint32_t generation, uint32_t componentId);

// componentIds = read | write | with | without, concatenated. The query belongs to the World (there is no destroy) and is
// cached by spec: the same combination returns the same pointer. In read/write, an unknown,
// repeated or tag component is a contract violation (OLY_ASSERT).
OLY_API OlyQuery* olyQueryCreate(OlyWorld* world, const uint32_t* componentIds, uint32_t readCount, uint32_t writeCount, uint32_t withCount, uint32_t withoutCount);
// Starts the iteration. *outBlockCount receives the number of blocks (non-empty tables) and *outDescriptors points to
// blocks × (2 + readCount + writeCount) uintptr_t: [count, address of the entities, address of each column
// (read, then write)...]. The descriptors stay valid until the olyQueryEnd of that iteration, even with nested
// iterations. Every olyQueryBegin needs an olyQueryEnd; until then, a structural change in the World is a contract violation. The write columns of every
// block count as changed (marked with the World's change tick) at olyQueryBegin; the read columns do not.
OLY_API OlyIteration* olyQueryBegin(OlyWorld* world, OlyQuery* query, uint32_t* outBlockCount, const uintptr_t** outDescriptors);
// Ends the innermost iteration; any other order is a contract violation (OLY_ASSERT).
OLY_API void olyQueryEnd(OlyWorld* world, OlyIteration* iteration);

#ifdef __cplusplus
}
#endif
