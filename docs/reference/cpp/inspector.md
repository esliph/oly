# Inspector in C++

[Reference](../../README.md#reference) · Related: [Plugins in C++](plugins.md), [Schema in C++](schema.md)

The `inspector` plugin lists the archetypes, the entities and the `.oly` resources of a `World`, and reads and writes any reflected field by path, with no code per component. It needs no window.
## Turn it on

```cmake
oly_add_game(<target>
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${gameSources}
  DEPENDS ecs app input native_host
  PLUGINS inspector)
```

Installing `inspector` registers no phase, system or resource, so a run with it is the same as a run without it. Include `oly/inspector/plugin.hpp` and reach the plugin with `engine.plugin<oly::inspector::Plugin>()`.

Only a type that the game's reflection table holds is reachable: a component or resource that is not in a `.oly` has no rows and cannot be written. The plugin is native only; `limits.md` lists the web inspector as not built.

## `oly::inspector::Plugin`

```cpp
Listing list() const;
std::vector<ecs::Entity> page(uint32_t archetype, uint32_t first, uint32_t count) const;
std::vector<FieldRow> componentRows(ecs::Entity entity) const;
std::vector<FieldRow> resourceRows() const;
WriteError write(ecs::Entity entity, std::string_view path, std::string_view text);
WriteError writeResource(std::string_view path, std::string_view text);
```

`list` and `page` each take one `World::image()`, so their cost grows with the number of entities.

| Call | Returns |
|---|---|
| `list` | `archetypes`, in creation order, each with the qualified names of its signature and its row count; `resources`, the inserted resources whose type the reflection table holds, in insertion order |
| `page` | up to `count` entities of the archetype at that index of `list().archetypes`, from row `first`, in row order; empty when the archetype or `first` is out of range |
| `componentRows` | the rows of the reflected components and tags of a live entity, in signature order; empty for a dead entity; a component that is not reflected has no rows |
| `resourceRows` | the rows of the inserted reflected resources, in the order of `list().resources` |

### Rows

A `FieldRow` is one line of the tree: `path`, `depth`, `kind`, `type`, `valueType`, `text` and `writable`.

| `kind` | What the row is | What follows it |
|---|---|---|
| `Type` | a component, tag or resource, at depth 0, with its qualified name as `path` | its fields at depth 1; nothing for a tag |
| `Struct` | a struct field, or a struct element of an array | its fields at depth + 1 |
| `Array` | an array field | one row per element, `path[i]`, at depth + 1 |
| `Value` | a scalar, an enum or an `entity` | nothing |

`valueType` is the struct or enum descriptor and null otherwise. `writable` is false for an `entity` value and for every row that is not a `Value`.

## Paths

A path is a qualified name followed by any sequence of `.<field>` and `[<index>]`:

```
game::Assembler.stock
game::Inventory.slots[3].count
```

The qualified name ends at the first `.` or `[`. An index is a decimal number below the array length. A path must end on a `Value`: a path that ends on a struct, an array or a tag is `UnknownPath`.

## Text

`text` is what a `Value` row shows and what `write` takes.

| Field | Text |
|---|---|
| integer | decimal |
| `f32`, `f64` | the shortest text that reads back as the same value (`std::to_chars`) |
| enum | the value name; the decimal number when the stored value has no name |
| `entity` | `index:generation`, or `null` for the null entity |

`write` reads the whole text with `std::from_chars`. Leading or trailing characters, an integer outside the width of the field (`256` into a `u8`, `-1` into a `u16`), a decimal point in an integer field and a float that is not finite are all `DoesNotFit`.

## `WriteError`

| Value | When |
|---|---|
| `None` | the field changed |
| `UnknownPath` | the type is unknown or not reflected, the entity lacks the component, the resource is not inserted, the field is unknown, an index is out of range, or the path does not end on a `Value` |
| `DeadEntity` | the entity is not alive |
| `DoesNotFit` | the text does not read as a value of the field's type |
| `UnknownEnumValue` | the text is not one of the enum's value names |
| `EntityFieldIsReadOnly` | the field is an `entity` |

The checks run in this order: dead entity, then the path, then the field. All of them run before the one copy of the field's bytes, so a refused write changes nothing.

## What it cannot do

- It shows no state machines, events, scheduled tasks or the action map.
- It never writes an `entity` field, because a wrong value would point at another entity.
- It reaches only reflected types, and only on the native host.
- A write is a write like any other for the change detection of a later phase; the inspector marks nothing.
