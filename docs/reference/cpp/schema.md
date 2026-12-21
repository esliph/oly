# Schema in C++

[Reference](../../README.md#reference) · Contract: [Schema](../contract/schema.md) · TypeScript: [Schema in TypeScript](../typescript/schema.md)

Headers: the generated `schema.generated.hpp`, `oly/app/schema.hpp`, `oly/app/game.hpp`, `oly/core/reflection.hpp`, `oly/core/stable_id.hpp` and `oly/core/identity.hpp`. The `.oly` language: [The `.oly` schema language](../../../engine/schema/format/README.md). The merge order and the ids: [Schema](../contract/schema.md).

## The kinds of entries

C++ gets every entry from the generated header:

```cpp
#include "schema.generated.hpp"
```

Every entry is in the C++ namespace of its file: `game` for the game's, `<plugin>` for a plugin's, `oly::<plugin>` for an engine plugin's and `oly::app` for the engine's own (`oly::app::Clock`). Write the namespace at each use, as in `game::Health`.

### Components, tags and events

A component, a tag or an event becomes a struct with the name written in the `.oly` (`game::Health`, `game::Enemy`, `game::EnemyDied`); a tag is an empty struct. The type is what every call takes: `context.get<game::Health>(entity)`, `context.emit(game::EnemyDied{...})`.

### Enums, structs and resources

An `enum` becomes an `enum class` over the smallest unsigned integer that holds its values (`enum class Recipe : uint8_t { gear, circuit, motor };`). A `struct` becomes a plain struct that a field can name, alone or in an array. A `resource` becomes a plain struct that is not a component: insert it with [`World::insertResource`](world-and-entities.md#resources). The header declares the enums and structs of a namespace before its components. A field that names a type of another namespace uses its full C++ name (`::oly::counting::Tally`), and a plugin's header includes the header of each namespace it names.

### Assets

An `asset Atlas` becomes a forward declaration, `struct Atlas;`, in its namespace, with its `Identity`: the game writes the struct, whose layout is whatever its loader makes, and binds it when it registers the loader. A field `handle<Atlas>` holds a handle to it, never the asset. The header declares the assets of a namespace with its enums and structs, in source order.

### Actions

An action becomes a handle in its namespace, typed by its kind (`oly::input::ButtonAction`, `oly::input::Axis2dAction` or `oly::input::PointerAction`) and resolved by its qualified name when the program starts: `actions->button(game::shoot)` ([Input in C++](input.md#buttonaction-axis2daction-pointeraction)).

### Machines and states

A `machine` becomes a type, its `MachineDefinition` and an `oly::app::Machine` handle (`game::game`). Each of its states becomes an `oly::app::State` handle in the same namespace, with its machine and its index: `game::playing` ([States in C++](states.md#machines-and-states)).

### `Identity`

```cpp
template <class T>
struct Identity;

template <class T>
concept HasIdentity = requires {
  { Identity<T>::qualifiedName } -> std::convertible_to<std::string_view>;
};
```

The header specializes `oly::core::Identity<T>` for every type of the schema, with its qualified name: `oly::core::Identity<game::Health>::qualifiedName` is `"game::Health"`. A type with an `Identity` has a [stable id](#stableidof) and is saved; `HasIdentity<T>` tells whether `T` has one.

## Field types

| `.oly` type | C++ type |
|---|---|
| `f32` | `float` |
| `f64` | `double` |
| `i8` `u8` `i16` `u16` `i32` `u32` `i64` `u64` | `int8_t` `uint8_t` `int16_t` `uint16_t` `int32_t` `uint32_t` `int64_t` `uint64_t` |
| `entity` | `oly::ecs::Entity` |
| `[T; N]` | `std::array<T, N>` |
| a `struct` or an `enum` | the generated struct or `enum class` |
| `handle<Atlas>`, `handle<railgun::Ammo>` | `oly::assets::Handle<::game::Atlas>`, `oly::assets::Handle<::railgun::Ammo>` (8 bytes, alignment 4); a header with a handle field includes `oly/assets/handle.hpp` |

A component, an event, a struct and a resource need at least one field: `oly-schema` stops with `component <Name> has no fields: use tag <Name>`, or `<kind> <Name> has no fields: <a kind> needs at least one field` for the others.

## What the build generates

On every build, `oly-schema` reads the game's `.oly` and the `.oly` of each plugin it turns on, and writes the generated files of the game ([CMake](../cmake.md)). They are build outputs: never committed, never edited.

| File | Holds | Compiled |
|---|---|---|
| `schema.generated.hpp` | the structs, the assets' forward declarations, their `Identity`, the action, machine and state handles | everywhere |
| `schema_declaration.generated.cpp` | `oly::app::declareSchema` | everywhere |
| `schema_reflection.generated.cpp` | `oly::app::reflectionTable` | everywhere |
| `schema_registry.generated.cpp` | the ids the C API resolves by stable id | web only |
| `game_setup.generated.cpp` | `oly::app::setUpGame` | everywhere |

### `schema.generated.hpp`

An excerpt:

```cpp
namespace game {
  struct Health {
    int32_t value;
  };

  struct Enemy {};

  struct EnemyDied {
    oly::ecs::Entity entity;
    float x;
    float y;
  };
}

namespace oly::core {
  template <>
  struct Identity<::game::Health> {
    static constexpr std::string_view qualifiedName = "game::Health";
  };
}

namespace game {
  inline const oly::input::ButtonAction shoot = oly::input::buttonAction("game::shoot");

  inline const oly::app::Machine game = oly::app::machineOf<Game>();
  inline const oly::app::State playing{game.id, 1};
}
```

Each struct is followed by `static_assert`s of its size, its alignment and each field offset ([Layout across languages](../contract/schema.md#layout-across-languages)). A type from a plugin is not defined here: the header includes the plugin's header, which has the same shape in the plugin's namespace.

### `oly::app::declareSchema`

```cpp
void declareSchema(Engine& engine);
```

Registers every component, tag and resource of the schema in the order of the [reflection table](#reflection-table), hands that table to the `Engine` ([`declareReflection`](engine-and-systems.md#enginedeclarereflection-and-enginereflection)), then declares the events, the actions and the machines in the merged order ([The order of the merged schema](../contract/schema.md#the-order-of-the-merged-schema)). `setUpGame` calls it. An `Engine` that already declares an event, an action or a machine stops it with `OLY_ASSERT` (`declareSchema: the Engine already declares events, actions or machines`).

### Reflection table

```cpp
std::span<const oly::core::TypeDescriptor> reflectionTable();
```

Declared in `oly/app/schema.hpp` and defined by `schema_reflection.generated.cpp`. It describes every type of the game's schema as constant data, so a tool or a save reads a type without its header. The order is the merged order, the engine's `app` first; inside one namespace, the enums, structs and assets in source order, then the components and tags, the resources, the events and the scope tags of the machines (`<namespace>::<machine>#scope`, kind `Tag`). An asset is listed as `{name, id, DescriptorKind::Asset, 0, 1, false, {}, {}}`: it has a qualified name and a stable id, and no layout.

### `TypeDescriptor` and `FieldDescriptor`

```cpp
enum class DescriptorKind : uint8_t { Component, Tag, Event, Struct, Enum, Resource, Asset };
enum class FieldType : uint8_t { F32, F64, I8, U8, I16, U16, I32, U32, I64, U64, Entity, Struct, Enum, Handle };

struct FieldDescriptor {
  std::string_view name;
  FieldType type;
  uint32_t offset;
  uint32_t arrayLength;
  StableId typeId;
};

struct TypeDescriptor {
  std::string_view qualifiedName;
  StableId stableId;
  DescriptorKind kind;
  uint32_t size;
  uint32_t alignment;
  bool hasPadding;
  std::span<const FieldDescriptor> fields;
  std::span<const std::string_view> enumValues;
};
```

| Member | Holds |
|---|---|
| `qualifiedName`, `FieldDescriptor::name` | NUL-terminated names |
| `stableId` | the stable id of `qualifiedName` |
| `size`, `alignment` | the layout `oly-schema` computed; an enum has its storage's, a tag and an asset have 0 and 1 |
| `hasPadding` | `true` when the fields do not fill `size`, or a struct the type holds has padding |
| `fields` | the fields, in order |
| `enumValues` | the names of an enum, in value order; empty for another kind |
| `arrayLength` | the length of an array field, 0 for a field that is not an array |
| `typeId` | the stable id of the struct or enum of the field or of its elements, or of the asset of a `Handle` field, `NoStableId` otherwise |

### `findTypeDescriptor`

```cpp
const TypeDescriptor* findTypeDescriptor(std::span<const TypeDescriptor> table, StableId stableId) noexcept;
```

The descriptor of `stableId` in `table`, by a linear search, or `nullptr`.

```cpp
const oly::core::TypeDescriptor* inventory = oly::core::findTypeDescriptor(oly::app::reflectionTable(), oly::core::stableIdOf("game::Inventory"));
```

### `stableIdOf`

```cpp
using StableId = uint64_t;
inline constexpr StableId NoStableId = 0;

constexpr StableId stableIdOf(std::string_view qualifiedName) noexcept;
```

The stable id of a qualified name: the 64-bit FNV-1a of its bytes, the same in every build, compiler and environment ([Stable ids](../../../engine/schema/format/README.md#stable-ids)). `NoStableId` is no id.

### `oly::app::setUpGame`

```cpp
void setUpGame(Engine& engine, PluginConfigs configs = {});
```

Defined by `game_setup.generated.cpp`. It calls `declareSchema`, then installs the game's plugins in dependency order, the dimension's plugin first, each with the `Config` set for it in `configs` or its defaults, and stops with `OLY_ASSERT` when `configs` holds a config for a plugin the game does not turn on ([Plugins in C++](plugins.md#pluginconfigs)). Call it once per `Engine`, before anything else is registered. `runGame` on the desktop and `olyEngineCreate` on the web call it ([Native host](../native-host.md), [C API](../c-api.md)); a `main` that drives the loop itself calls it.
