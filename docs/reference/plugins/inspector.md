# inspector

[Reference](../../README.md#reference) · [Plugins](README.md)

Lists the archetypes, the entities and the `.oly` resources of a `World`, and reads and writes any reflected field by its field path, with no code per type. It needs no window: the panel on the desktop is [inspector_imgui](inspector-imgui.md).

## Turn it on

`PLUGINS inspector` in `oly_add_game` ([CMake](../cmake.md)). Turning on `inspector_imgui` turns it on too.

```cmake
oly_add_game(<target>
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${gameSources}
  DEPENDS ecs app input native_host
  PLUGINS inspector)
```

| | |
|---|---|
| CMake target | `oly::inspector` |
| C++ namespace and header | `oly::inspector`, `oly/inspector/plugin.hpp` |
| environments | `native` only: a `web` build does not build it, and `PLUGINS inspector` stops configure with `unknown plugin inspector` |

The plugin has no schema. Installing it registers no phase, system or resource: a run with it is the same as a run without it. A game reaches it with `engine.plugin<oly::inspector::Plugin>()` ([Plugins in C++](../cpp/plugins.md)).

It reaches only the types of the game's reflection table ([Schema in C++](../cpp/schema.md)): a component or resource that no `.oly` declares has no rows and cannot be written.

## Calls

### `oly::inspector::Plugin`

```cpp
class Plugin final : public app::Plugin {
 public:
  Listing list() const;
  Page page(const ArchetypeSummary& archetype, uint32_t first, uint32_t count) const;
  std::vector<FieldRow> componentRows(ecs::Entity entity) const;
  std::vector<FieldRow> resourceRows() const;
  WriteError write(ecs::Entity entity, std::string_view path, std::string_view text);
  WriteError writeResource(std::string_view path, std::string_view text);
};
```

| Call | Returns |
|---|---|
| `list` | the archetypes of the `World`, in ascending archetype id, and the inserted resources whose type the reflection table holds, in insertion order |
| `page` | up to `count` entities of the archetype that `archetype` names, from row `first`, in row order; no entities when `first` is out of range, and no entities with `stale` set when the archetype was removed or its id reused since `list` |
| `componentRows` | the rows of the reflected components and tags of a live entity, in `ComponentId` order; empty for a dead entity |
| `resourceRows` | the rows of the inserted reflected resources, in the order of `list().resources` |
| `write` | writes one field of a component of `entity` from `text` |
| `writeResource` | writes one field of a resource from `text` |

`list` and `page` each take one `World::image()`, so their cost grows with the number of entities. Call them between steps: `World::image` stops with `OLY_ASSERT` while a query iterates or while a `CommandBuffer` holds an entity it reserved and did not flush ([World and entities in C++](../cpp/world-and-entities.md)).

### `Listing`, `ArchetypeSummary` and `Page`

```cpp
struct ArchetypeSummary {
  uint32_t id;
  std::vector<std::string_view> components;
  uint32_t rowCount;
};

struct Listing {
  std::vector<ArchetypeSummary> archetypes;
  std::vector<const core::TypeDescriptor*> resources;
};

struct Page {
  std::vector<ecs::Entity> entities;
  bool stale;
};
```

`id` is the archetype's id in the `World`. The `World` removes an archetype that stays empty and gives its id to a later one ([World](../cpp/world-and-entities.md#worldcollectarchetypes)), so `page` checks that the id still holds the same components. A `stale` page means: call `list` again. `components` holds the name of each type of the archetype's signature: the qualified name of a schema type, the C++ name of any other. `rowCount` is its number of entities. `resources` holds the type descriptor of each listed resource.

### `FieldRow` and `RowKind`

```cpp
enum class RowKind : uint8_t { Type, Struct, Array, Value };

struct FieldRow {
  std::string path;
  uint32_t depth;
  RowKind kind;
  core::FieldType type;
  const core::TypeDescriptor* valueType;
  std::string text;
  bool writable;
};
```

A row is one line of a tree. `path` is the [field path](#field-paths) of the row, `depth` its level in the tree.

| `kind` | The row is | The rows under it |
|---|---|---|
| `Type` | a component, tag or resource, at depth 0, with its qualified name as `path` | its fields, at depth 1; none for a tag |
| `Struct` | a struct field, or a struct element of an array | its fields, at depth + 1 |
| `Array` | an array field | one row per element, `<path>[<index>]`, at depth + 1 |
| `Value` | a scalar, an enum, an `entity` or a `handle` | none |

`type` is the field's type. `valueType` is the descriptor of the struct or enum, the descriptor of the asset of a `handle` field when the table holds it, and null for any other field. `text` is the value of a `Value` row ([Text](#text)), empty for the others. `writable` is `true` only for a `Value` row whose type is neither `entity` nor `handle`.

## Field paths

A field path is a qualified name followed by any sequence of `.<field>` and `[<index>]`:

```
game::Assembler.stock
game::Inventory.slots[3].count
camera2d::Camera.zoom
```

The qualified name ends at the first `.` or `[`. An index is a decimal number below the length of the array. A path that `write` takes ends on a `Value`: a path that ends on a struct, an array or a type is `UnknownPath`.

## Text

`text` is what a `Value` row shows, and what `write` and `writeResource` take; a `handle` row is shown only.

| Field | Text |
|---|---|
| integer | decimal |
| `f32`, `f64` | the shortest text that reads back as the same value |
| enum | the name of the value; the decimal number when the stored value has no name |
| `entity` | `<index>:<generation>`, or `null` for the null entity |
| `handle` | `<path> (<state>)`, the path and the `LoadState` the asset server holds (`a.txt (Loaded)`); `null` for the null handle; `stale` for a handle whose asset was freed |

`write` reads the whole text. Characters before or after the number, an integer outside the range of the field (`256` into a `u8`, `-1` into a `u16`), a decimal point in an integer field and a float that is not finite are `DoesNotFit`.

## `WriteError`

```cpp
enum class WriteError : uint8_t { None, UnknownPath, DeadEntity, DoesNotFit, UnknownEnumValue, EntityFieldIsReadOnly };
```

| Value | When |
|---|---|
| `None` | the field changed |
| `UnknownPath` | the type is unknown or not reflected, the entity lacks the component, the resource is not inserted, a field is unknown, an index is out of range, the path does not end on a `Value`, or the field is a `handle` |
| `DeadEntity` | the entity is not alive (`write` only) |
| `DoesNotFit` | the text does not read as a value of the field's type |
| `UnknownEnumValue` | the text is not a value name of the enum |
| `EntityFieldIsReadOnly` | the field is an `entity` |

The checks run in this order: the entity, then the path, then the text. All of them run before the field's bytes are copied, so a refused write changes nothing.

```cpp
oly::inspector::Plugin& inspector = engine.plugin<oly::inspector::Plugin>();

const oly::inspector::WriteError error = inspector.writeResource("camera2d::Camera.zoom", "2");
```

## Limits

- It shows no machines, events, scheduled tasks or action map.
- It never writes an `entity` or a `handle` field.
- A field whose struct or enum the reflection table lacks, or an enum whose size is not 1, 2, 4 or 8 bytes, has no row, and its path is `UnknownPath`.
- A write is an ordinary write: the inspector marks nothing.
