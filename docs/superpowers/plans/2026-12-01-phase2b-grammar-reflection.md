# Phase 2b — grammar and reflection Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The `.oly` grammar gains `struct`, `enum`, `resource`, `u64`/`i64`, fixed arrays and references to the types of
other namespaces; `oly-schema` generates a reflection table that C++, the C API and TS read, and the TS load check
compares types field by field (row 8).

**Architecture:** `oly-schema` resolves every field to a scalar, a struct or an enum, of its own file or of a namespace
the file may see, and lays out nested structs and arrays with natural alignment. The C++ emitter writes enums, structs
and resources beside the components, and a fourth file, `schema_reflection.generated.cpp`, defines
`oly::app::reflectionTable()` as `core::TypeDescriptor` data. The C API reads that table; TS generates the same
descriptors, reads and writes the new field types through `fields.ts`, and checks each imported type against the
module's table at load. CMake hands each plugin's generation the `.oly` of its dependencies.

**Tech Stack:** C++20, CMake ≥ 3.25, doctest, TypeScript (ES2022, `BigInt64Array`), POSIX sh, Docker through `./spur`.

**Spec:** `docs/superpowers/specs/2026-11-27-phase2-reflection-plugins-design.md` (called *the spec*): §5.7, the 2b row
of §5.12 and the row 8 part of §5.15. Phase 2 of `docs/superpowers/specs/2026-11-24-aaa-roadmap-design.md` (called
*the roadmap*). Plan 2a (`docs/superpowers/plans/2026-11-30-phase2a-identity-plugins.md`) has landed; its "Decisions
this plan adds to the spec" still hold. Read the spec sections and that list before any task.

## Decisions this plan adds to the spec

The spec leaves these to the builder (§8) or does not cover them. Each is fixed here so every task uses the same names.

- **The engine's own `.oly` (§5.8) moves to plan 2c.** Its only reader is the save, and the save decides which clock
  fields it needs. Until then `app` stays a reserved name that no file declares, and a reference to `app::...` is
  refused like any namespace a file may not see. Flagged for the user's review.
- **The map's seed moves to plan 2c** with the rebuild phase that derives the map from it. 2b closes row 8 with
  `resource Random { state: u64 }`.
- **Declared before use.** A field names a struct or an enum declared earlier in its own file, or one of a namespace
  the file may see. A struct cannot contain itself. This rules out cycles and fixes the emission order: in C++ and TS a
  namespace emits its enums and structs first, in source order, then the other declarations as today.
- **Grammar** (exact form for `engine/schema/format/README.md`):
  ```
  declaration = component | event | tag | action | machine | struct | enum | resource ;
  struct      = "struct" word "{" [ fields ] "}" ;
  resource    = "resource" word "{" [ fields ] "}" ;
  enum        = "enum" word "{" word { "," word } [ "," ] "}" ;
  field       = word ":" fieldType ;
  fieldType   = element | "[" element ";" word "]" ;
  element     = scalar | reference ;
  reference   = word [ "::" word ] ;
  scalar      = "f32" | "f64" | "i8" | "u8" | "i16" | "u16" | "i32" | "u32" | "i64" | "u64" | "entity" ;
  ```
  The lexer adds the tokens `[`, `]`, `;` and `::` (two colons with nothing between them).
- **Naming and limits.** Struct, enum and resource names are PascalCase and share the file's one set of names. Enum
  values are camelCase, not C++ reserved words, unique inside their enum, and do not take a name of the file. A struct
  and a resource need at least one field, an enum at least one value. An array length is a decimal literal from 1 to
  65535. An array element is a scalar, a struct or an enum, never an array. A type larger than 2147483647 bytes is
  refused.
- **Enum storage.** `u8` up to 256 values, `u16` up to 65536, `u32` above. In C++ `enum class Recipe : uint8_t { gear,
  circuit, motor };`.
- **Layout.** A struct field takes the struct's size and alignment; an array takes its element's alignment and `N`
  times its size; an enum its storage. A type *has padding* when the sum of its fields' sizes (arrays times their
  length) is less than its size, or a struct it holds has padding.
- **Visibility.** `PluginSource` gains `std::vector<std::string> uses`: the plugins whose namespaces the file may
  name, already transitive. A plugin's file sees its own namespace and its `uses`; the game's file sees every plugin of
  the merge. `parseSchema` takes the schemas a file sees; `mergeSchemas` passes them.
- **`oly-schema` command line**: `oly-schema [<game.oly>] [--plugin <p>=<file.oly> ...] [--engine-plugin <p>=<file.oly>
  ...] [--uses <p>=<q>[,<q>...] ...] --emit <emitter>=<target> ...`. `--uses` names a plugin given by `--plugin` or
  `--engine-plugin` and lists, comma-separated, every plugin it may see (CMake passes the transitive closure). A plugin
  without `--uses` sees none. A `--uses` that names a plugin not given, or a seen plugin not given before it, is an
  error naming both.
- **C++ names.** A reference to another namespace is written with its full C++ name (`::oly::counting::Tally` for an
  engine plugin, `::thruster::Part` for a public one). An array field is `std::array<T, N>`. Every enum, struct and
  resource gets an `Identity` specialization, like a component. A plugin header includes the generated headers of the
  namespaces its fields reference, and no other.
- **Reflection in C++** (`engine/runtime/core/include/oly/core/reflection.hpp`):
  ```cpp
  enum class DescriptorKind : uint8_t { Component, Tag, Event, Struct, Enum, Resource };
  enum class FieldType : uint8_t { F32, F64, I8, U8, I16, U16, I32, U32, I64, U64, Entity, Struct, Enum };

  struct FieldDescriptor {
    std::string_view name;
    FieldType type;
    uint32_t offset;
    uint32_t arrayLength; // 0 when the field is not an array
    StableId typeId; // the struct or enum of the field or of its elements, NoStableId otherwise
  };

  struct TypeDescriptor {
    std::string_view qualifiedName;
    StableId stableId;
    DescriptorKind kind;
    uint32_t size;
    uint32_t alignment;
    bool hasPadding;
    std::span<const FieldDescriptor> fields;
    std::span<const std::string_view> enumValues; // in value order, empty unless kind is Enum
  };

  const TypeDescriptor* findTypeDescriptor(std::span<const TypeDescriptor> table, StableId stableId) noexcept;
  ```
  A tag has size 0 and alignment 1; a machine's scope tag is a `Tag` with the qualified name `<ns>::<machine>#scope`.
  An enum descriptor's size and alignment are its storage's.
- **The table.** `oly/app/schema.hpp` declares `std::span<const core::TypeDescriptor> reflectionTable();`, defined by
  the game's generated `schema_reflection.generated.cpp` (every environment). Order: the merge order of namespaces;
  inside one, enums and structs in source order, then components and tags (ComponentId order), resources, events, and
  the machines' scope tags. Strings are string literals, so each `name` is NUL-terminated (the C API relies on it).
  Offsets and sizes are oly-schema's numbers, which the header's `static_assert`s already tie to the C++ layout.
- **C API** (`c_api.h`): `OLY_DESCRIPTOR_COMPONENT` … `OLY_DESCRIPTOR_RESOURCE` (0–5) and `OLY_FIELD_F32` …
  `OLY_FIELD_ENUM` (0–12), `static_assert`ed against the core enums like `OLY_ACTION_*`;
  ```c
  typedef struct OlyFieldDescriptor {
    uint32_t type;
    uint32_t offset;
    uint32_t arrayLength;
    uint32_t typeIdLow;
    uint32_t typeIdHigh;
  } OlyFieldDescriptor;

  OLY_API uint32_t olyReflectionCount(void);
  OLY_API uint32_t olyReflectionFind(uint32_t stableIdLow, uint32_t stableIdHigh); // an index, or OLY_UNRESOLVED
  // index is what olyReflectionFind returned, or below olyReflectionCount(), unchecked.
  OLY_API const char* olyReflectionName(uint32_t index);
  OLY_API uint32_t olyReflectionKind(uint32_t index);
  OLY_API uint32_t olyReflectionSize(uint32_t index);
  OLY_API uint32_t olyReflectionAlignment(uint32_t index);
  OLY_API uint32_t olyReflectionFieldCount(uint32_t index);
  OLY_API const char* olyReflectionFieldName(uint32_t index, uint32_t field);
  OLY_API void olyReflectionField(uint32_t index, uint32_t field, OlyFieldDescriptor* out);
  OLY_API uint32_t olyReflectionEnumValueCount(uint32_t index);
  OLY_API const char* olyReflectionEnumValueName(uint32_t index, uint32_t value);
  ```
- **TS descriptors.** `ScalarType` gains `"u64" | "i64"`. New in `schema.ts`: `StructType<Name, F>` (`kind: "struct"`,
  `name`, `stableId`, `fields`, `layout`), `ResourceType<Name, F>` (`kind: "resource"`, same members), `EnumType<Name,
  Values>` (`kind: "enum"`, `name`, `stableId`, `storage: "u8" | "u16" | "u32"`, `valueNames: readonly string[]`,
  `values: { readonly [K in Values[number]]: number }`), `ArraySpec<E>` (`kind: "array"`, `element: E`, `length`), and
  `FieldSpec = ScalarType | EnumType | StructType | ArraySpec<ScalarType | EnumType | StructType>`; `Fields` becomes
  `Readonly<Record<string, FieldSpec>>`. `Namespace` gains `structs`, `enums` and `resources`. Constructors in
  `generated.ts`: `structType`, `resourceType`, `enumType(name, stableId, storage, valueNames)`, `arrayOf(element,
  length)`.
- **TS values.** `u64` and `i64` read and write `bigint`; an enum is its index as a `number`; a struct is an object of
  its fields; an array is a `readonly` array of its elements. A value to write is partial at every level: a missing
  field or array element is written as zero bits, except `entity`, which keeps today's rule. An array value longer
  than the field's length is a `ContractError` naming the operation, the type and the field.
- **TS views.** A `u64`/`i64` field is a `BigReadField`/`BigWriteField` (`get(row): bigint`, `set(row, value: bigint)`,
  `raw()` over `BigInt64Array`/`BigUint64Array`); an enum field is a `ReadField` over its storage; a struct field is a
  nested view object; an array field is an `ArrayView<V>` with `length` and `at(index): V`, whose element views are
  built with the view. `at` out of range is a `ContractError` naming the field and the index.
- **TS cross-namespace imports.** A module that names another namespace's struct or enum imports that module as
  `import * as $<ns> from "./<ns>.generated.js";` and writes `$<ns>.<Name>`. `$` cannot appear in a `.oly` name, so
  the import never collides with a constant.
- **TS load check.** Each component, tag, event, struct, enum and resource of an imported namespace is found in the
  module's table by stable id and compared: kind, size and alignment (today's message, kept), then the fields in order
  (`field <i>: <name> <type>[<length>] at <offset> in WASM, <name> <type>[<length>] at <offset> in TS`, with `<type>`
  the scalar or the qualified name of the struct or enum, and `[<length>]` only for an array), then an enum's values
  (`values <a, b> in WASM, <a, c> in TS`). Each type reports its first difference only. Components and events still
  resolve through `olyResolveComponent` and `olyResolveEvent` for their ids.
- **ECS.** Resources keep their `resourceIdOf` as today; reflection is generated data and needs no ECS change, so no
  task touches `table`, `archetype`, `query*`, `command_buffer` or `world`.
- **Enxame.** `game::Random { state: u64 }` is a resource of `enxame.oly`. `enxame_core` does not see the generated
  header, so `games/enxame/core/random.hpp` becomes free functions over the state word — `uint64_t nextU64(uint64_t&
  state)`, `float nextFloat(uint64_t& state)`, `uint32_t nextBelow(uint64_t& state, uint32_t bound)`, `bool
  chance(uint64_t& state, float probability)` — and `TileMap::generate` takes `uint64_t& randomState`. The sequence is
  the same SplitMix64, so every world hash stays.
- **`camera2d::Camera`** becomes `resource Camera { x: f32, y: f32, zoom: f32 }` in `camera2d.oly`, as plan 2a
  promised; `install` inserts `Camera{0.0f, 0.0f, 1.0f}`, since a generated struct has no default member values.

## Global Constraints

- Toolchain only in Docker through `./spur` from Git Bash; there is no C++ compiler on the host. Git runs on the host.
- Code follows `docs/reference/contributor/code-style.md` and the project copy of the style skill in
  `.claude/skills/code-style/` (a blank line separates a block's preparation from the block; no comment that an
  assert, a name or a test already says). Generated code follows the same rules where a human reads it.
- Glossary names only, no aliases or compatibility `using` with old names. Game names never in `engine/` or
  `plugins/`; `engine/` never depends on `plugins/`; a plugin never depends on its game.
- No 2D-only type or rule in `core`, `ecs`, `input`, `app` or `capi` (roadmap rule 1). `essentials3d`'s tests stay
  green in every task.
- The identity string never carries `oly::`: `counting::Tally`, whether the plugin is the engine's or a third party's.
- Stable id: 64-bit FNV-1a of the qualified name's bytes; every new declaration (struct, enum, resource) has one, and
  `checkStableIds` covers it.
- New tests use the `add-test-case` skill. Every test that runs a frame or changes a `World` ends with
  `CHECK_INVARIANTS(...)` (or `checkInvariants` with its message) after its last frame; a TS test that makes a `World`
  checks `world.checkInvariants()` is `null` before `dispose`.
- `SchemaError` messages start with the file, line and column; `OLY_ASSERT` messages name the operation and the
  qualified name; TS `ContractError` messages follow `values.ts` (`<operation> e=<entity> type=<name>: <reason>`).
- No task changes `table`, `archetype`, `query*`, `command_buffer` or `world`.
- A public API change updates `docs/` and `CHANGELOG.md` `## Unreleased` in the same commit, following
  `docs/reference/contributor/docs-style.md`: a new call goes under `### Migration` with "A game keeps working without
  it"; a changed one under `### Breaking`.
- Engine tests: `./spur test` (preset `debug-asan`, which also builds the native fixture games); a subset with
  `./spur test -R '<regex>'` on ctest names `<module>.<suite>` (`schema.parser`, `schema_typescript.emitter`,
  `capi.c_api`, `fixture.plugins`). Expected end: `100% tests passed`.
- Web tests: `./spur games-test` (it runs `./spur ts`, which regenerates every TS schema, then ctest:
  `ts.core.unit`, `ts.testing.wasm`). Expected end: `100% tests passed`.
- Enxame tests: `./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'`. Expected
  end: `100% tests passed`, with every `enxame.hash.*` and `enxame.replay_determinism` value unchanged.
- Format check: `./spur format-check $(git ls-files -co --exclude-standard '*.cpp' '*.hpp')`.
- Every shell block is self-contained: it starts at the repository root and defines its own variables.
- Commits: English, conventional prefix, short subject, no spec or plan citation. Each message ends with
  `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Review Focus

1. **An enum reordered between the TS module and the WASM module, at the same size.** Expected: `loadRuntime` rejects,
   naming the enum and both value lists; values are never read as other values. Test: Task 9, `reordered_enum`.
2. **A `u64` above 2^53 through TS.** Expected: `2n ** 64n - 1n` written by `world.add` reads back exactly through
   `world.get`, a query view and an event view. Test: Task 8.
3. **The last element of an array field, written by a view.** Expected: writing `slots.at(15)` of row 1 changes
   neither row 0, row 2, nor the field after `slots` in row 1 (stride and offset are right). Test: Task 8.
4. **A struct with padding** (`u8` then `u32`). Expected: offsets 0 and 4, size 8, `hasPadding` true in the table and
   in TS, and a TS write leaves the padding bytes zero. Tests: Task 1 (layout), Task 5 (table), Task 8 (write).
5. **A plugin file that names a namespace it does not depend on.** Expected: `oly-schema` fails naming the file, the
   field and the namespace, and the build stops before any header is written. Test: Task 2 (merge corpus).

---

### Task 1: The grammar and layout in one file

Parse, validate and lay out `struct`, `enum`, `resource`, `u64`, `i64`, arrays and references, for a file alone
(`parseSchema` with nothing visible). References to other namespaces arrive in Task 2; the emitters learn the new
declarations in Tasks 3, 5 and 7 and until then skip them (no fixture uses them before Task 3).

**Files:**
- Modify: `engine/schema/codegen/include/oly/schema/schema.hpp`, `layout.hpp`
- Modify: `engine/schema/codegen/src/parser.cpp`, `validation.cpp`, `layout.cpp`, `schema.cpp`
- Modify (compile only: `field.type` becomes `field.scalar`): `engine/schema/codegen/src/cpp_emitter.cpp`,
  `engine/environments/web/clients/typescript/codegen/src/typescript_emitter.cpp`
- Create: `engine/schema/format/corpus/valid/data_types.oly` and the invalid files listed in Step 1
- Modify: `engine/schema/format/corpus/invalid/unknown_scalar.oly`, `unknown_declaration.oly` (new messages)
- Test: `engine/schema/codegen/tests/parser.cpp`, `layout.cpp`
- Docs: `engine/schema/format/README.md` (grammar, lexical rules, naming table, layout)

**Interfaces:**
- Produces, in `oly::schema`:
  ```cpp
  enum class ScalarType : uint8_t { F32, F64, I8, U8, I16, U16, I32, U32, I64, U64, Entity };
  enum class TypeKind : uint8_t { Component, Tag, Event, Struct, Enum, Resource };
  enum class FieldKind : uint8_t { Scalar, Struct, Enum };

  struct Field {
    std::string name{};
    FieldKind kind = FieldKind::Scalar;
    ScalarType scalar = ScalarType::F32; // the scalar, or an enum's storage
    std::string typeNamespace{}; // the struct or enum, when kind is not Scalar
    std::string typeName{};
    uint32_t arrayLength = 0; // 0 when the field is not an array
    uint32_t offset = 0;
    SourceLocation location{};
  };

  struct EnumValue {
    std::string name{};
    SourceLocation location{};
  };
  ```
  `Type` gains `std::vector<EnumValue> values` and `bool hasPadding`; an enum's `Type` has no fields, its storage in
  `layout` and `Type::storage` (`ScalarType`). `Schema` gains `structs`, `enums` and `resources` (`std::vector<Type>`,
  source order). `std::string_view typeKindName(TypeKind)` returns `"struct"`, `"enum"`, …
  `parseSchema(source, fileName, namespaceName = GameNamespace, std::span<const Schema* const> visible = {})`.
  `const Type* findDataType(const Schema&, std::string_view name)` finds a struct or an enum by its short name.

- [ ] **Step 1: Write the failing tests and corpus files**

Corpus, valid `data_types.oly`:

```
enum Recipe { gear, circuit, motor }
struct ItemStack { item: u16, count: u16 }
component Inventory { slots: [ItemStack; 16], recipe: Recipe, seed: u64 }
resource Random { state: u64 }
struct Pair { small: u8, large: u32 }
event Spent { amount: i64, pair: Pair }
```

Corpus, invalid (first line `# expect: <line>:<column>: <message>`, declarations from line 2):

| File | Line 2 onward | Expected message |
|---|---|---|
| `unknown_scalar.oly` (changed) | `component A { x: f16 }` | `2:18: unknown type "f16" for field x in A; use a scalar (f32, f64, i8, u8, i16, u16, i32, u32, i64, u64, entity), or a struct or enum declared above` |
| `unknown_declaration.oly` (changed) | `comp A { x: f32 }` | `2:1: unknown declaration "comp"; use component, tag, event, action, machine, struct, enum or resource` |
| `struct_declared_below.oly` | `component A { s: S }` / `struct S { x: f32 }` | `2:18: S is declared after field s in A: declare it first` |
| `struct_contains_itself.oly` | `struct S { inner: S }` | `2:19: struct S cannot contain itself` |
| `component_as_field_type.oly` | `component P { x: f32 }` / `component A { p: P }` | `3:18: P is a component; a field takes a scalar, a struct or an enum` |
| `empty_struct.oly` | `struct S { }` | `2:8: struct S has no fields: a struct needs at least one field` |
| `empty_resource.oly` | `resource R { }` | `2:10: resource R has no fields: a resource needs at least one field` |
| `empty_enum.oly` | `enum E { }` | `2:6: enum E has no value: an enum needs at least one` |
| `repeated_enum_value.oly` | `enum E { a, b, a }` | `2:16: repeated value "a" in enum E` |
| `enum_value_name.oly` | `enum E { Big }` | `2:10: invalid enum value "Big" in E: use camelCase ([a-z][A-Za-z0-9]*) and avoid C++ reserved words` |
| `array_length_zero.oly` | `component A { x: [f32; 0] }` | `2:24: array length "0" of field x in A: use an integer from 1 to 65535` |
| `array_length_word.oly` | `component A { x: [f32; n] }` | `2:24: array length "n" of field x in A: use an integer from 1 to 65535` |
| `array_of_array.oly` | `component A { x: [[u8; 2]; 2] }` | `2:19: field x in A: an array element is a scalar, a struct or an enum, not an array` |
| `foreign_namespace_alone.oly` | `component A { x: inventory::Stack }` | `2:18: field x in A names namespace inventory, which this file cannot see` |
| `type_too_large.oly` | `struct S { x: [f64; 65535] }` / `struct T { s: [S; 65535] }` | `3:8: struct T is larger than 2147483647 bytes` |

Tests in `parser.cpp`:

```cpp
TEST_CASE("data declarations keep source order per kind and resolve their fields") {
  const oly::schema::Schema schema = oly::schema::parseSchema(
    "enum Recipe { gear, circuit, motor }\n"
    "struct ItemStack { item: u16, count: u16 }\n"
    "component Inventory { slots: [ItemStack; 16], recipe: Recipe, seed: u64 }\n"
    "resource Random { state: u64 }\n",
    "test.oly");

  REQUIRE(schema.enums.size() == 1);
  REQUIRE(schema.structs.size() == 1);
  REQUIRE(schema.resources.size() == 1);
  CHECK(schema.enums[0].values.size() == 3);
  CHECK(schema.enums[0].values[1].name == "circuit");
  const oly::schema::Field& slots = schema.types[0].fields[0];
  CHECK(slots.kind == oly::schema::FieldKind::Struct);
  CHECK(slots.typeNamespace == "game");
  CHECK(slots.typeName == "ItemStack");
  CHECK(slots.arrayLength == 16);
  CHECK(schema.types[0].fields[1].kind == oly::schema::FieldKind::Enum);
  CHECK(schema.types[0].fields[1].scalar == oly::schema::ScalarType::U8);
  CHECK(schema.resources[0].fields[0].scalar == oly::schema::ScalarType::U64);
}

TEST_CASE("a struct, an enum and a resource get the stable id of their qualified name") {
  const oly::schema::Schema schema = oly::schema::parseSchema("enum E { a }\nstruct S { x: f32 }\nresource R { x: f32 }\n", "test.oly", "inventory");

  CHECK(schema.enums[0].stableId == oly::core::stableIdOf("inventory::E"));
  CHECK(schema.structs[0].stableId == oly::core::stableIdOf("inventory::S"));
  CHECK(schema.resources[0].stableId == oly::core::stableIdOf("inventory::R"));
}

TEST_CASE("a field may be named resource, since keywords count only at the start of a declaration") {
  CHECK_NOTHROW(oly::schema::parseSchema("component A { resource: u32 }\n", "test.oly"));
}
```

(`struct` and `enum` stay refused as field names by the C++ reserved-word rule.)

Tests in `layout.cpp` (with the file's existing helpers; a nested type comes from `parseSchema`):

```cpp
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
```

- [ ] **Step 2: Run the tests to verify they fail**

Run: `./spur test -R '^schema\.'`
Expected: FAIL — the new tests do not compile (`schema.enums`, `FieldKind`), and the corpus cases fail.

- [ ] **Step 3: Implement the model, the parser, the validation and the layout**

The lexer adds `LeftBracket`, `RightBracket`, `Semicolon` and `DoubleColon` (`::`; a single `:` stays `Colon`). The
parser reads a field type as `element` or `[ element ; length ]`; the length is a `Word` checked by the validation.
Resolution runs after the parse, over the declarations in source order, holding the set of enums and structs already
complete: an unqualified name resolves in that set (a name declared later gives "declared after", the declaration's
own name gives "cannot contain itself", a component, tag, event or resource name gives "is a component" with its
kind); a qualified name resolves in `visible` by namespace, or fails with "cannot see". `computeLayout(std::vector<Field>&,
const Schema& own, std::span<const Schema* const> visible)` computes in `uint64_t` and the parse fails with "larger
than" when the size exceeds `0x7FFFFFFF`; the enum's storage and size are set before any field uses it.
`checkStableIds` (Task 2 extends it to the merge) already gets the new kinds through `parseSchema`'s id assignment.

- [ ] **Step 4: Run the tests to verify they pass**

Run: `./spur test -R '^schema\.'`
Expected: `100% tests passed`.

- [ ] **Step 5: Update `engine/schema/format/README.md`, then commit**

The grammar of "Decisions", the lexical rule for `[`, `]`, `;` and `::`, the naming table rows for structs, enums,
resources, enum values and array lengths, the "declared before use" rule, and the layout of `u64`, `i64`, arrays,
structs and enums. No `CHANGELOG.md` entry yet: Task 3 adds the one a game can see.

```bash
git add engine/schema engine/environments/web/clients/typescript/codegen/src/typescript_emitter.cpp
git commit -m "feat(schema): parse structs, enums, resources, 64-bit integers and arrays

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 2: References across namespaces

**Files:**
- Modify: `engine/schema/codegen/include/oly/schema/schema.hpp` (`PluginSource::uses`), `generator.hpp` (usage text)
- Modify: `engine/schema/codegen/src/merge.cpp`, `identity.cpp`, `generator.cpp`
- Create: merge corpus folders listed in Step 1
- Modify: `engine/schema/codegen/tests/merge.cpp` (`pluginSourceOf` reads `# uses:`), `generator.cpp`
- Docs: `engine/schema/format/README.md` (references), `docs/explanation/architecture/schema-and-codegen.md` (usage
  line and `--uses`), `docs/explanation/architecture/plugins.md` (schema merge: a plugin's file sees its `PLUGINS`)

**Interfaces:**
- Consumes: Task 1's `parseSchema(..., visible)`.
- Produces: `PluginSource { std::string name; std::string fileName; std::string source; bool engine = false;
  std::vector<std::string> uses{}; }`; `mergeSchemas` passes each plugin the already-parsed schemas of its `uses` and
  the game every plugin; `checkStableIds` covers structs, enums and resources. The command line of "Decisions".

- [ ] **Step 1: Write the failing tests and corpus folders**

A merge corpus plugin file may start with `# uses: <p>[, <p>...]`; `pluginSourceOf` reads that line into `uses` (the
rest of the file is the source, comments included).

| Folder | Files | `game.oly` first line |
|---|---|---|
| `ok_reference_dependency` | `1-counting.oly`: `struct Tally { hits: u32 }`; `2-doubling.oly`: `# uses: counting` / `component Ledger { tallies: [counting::Tally; 2] }` | `# expect: ok`, then `component Board { tally: counting::Tally }` |
| `reference_not_a_dependency` | `1-counting.oly`: `struct Tally { hits: u32 }`; `2-doubling.oly`: `component Ledger { tally: counting::Tally }` | `# expect: 2-doubling.oly:1:27: field tally in Ledger names namespace counting, which this file cannot see` |
| `reference_unknown_type` | `1-counting.oly`: `struct Tally { hits: u32 }` | `# expect: game.oly:2:22: counting has no struct or enum Missing` / `component Board { x: counting::Missing }` |
| `reference_app` | (none) | `# expect: game.oly:2:22: field x in Board names namespace app, which this file cannot see` / `component Board { x: app::Clock }` |
| `uses_later_plugin` | `1-doubling.oly`: `# uses: counting` / `tag Marker`; `2-counting.oly`: `tag Other` | `# expect: 1-doubling.oly:1:1: plugin doubling uses counting, which is not given before it` |

Each file holds exactly the lines shown, one per `/`; a `# uses:` line is line 1 of its file, and the positions
above count it.

In `merge.cpp`:

```cpp
TEST_CASE("a struct of a dependency lays out inside the plugin that names it") {
  const oly::schema::PluginSource counting{"counting", "counting.oly", "struct Tally { hits: u32, last: entity }\n"};
  const oly::schema::PluginSource doubling{"doubling", "doubling.oly", "component Ledger { tallies: [counting::Tally; 2] }\n", false, {"counting"}};
  const oly::schema::PluginSource plugins[] = {counting, doubling};

  const oly::schema::Schema schema = oly::schema::mergeSchemas(plugins, "", "game.oly");

  REQUIRE(schema.types.size() == 1);
  CHECK(schema.types[0].fields[0].typeNamespace == "counting");
  CHECK(schema.types[0].layout.size == 24);
}

TEST_CASE("two structs with one stable id are refused, naming both") {
  CHECK_THROWS_WITH_AS(oly::schema::checkStableIds(oly::schema::parseSchema("struct A { x: f32 }\nenum B { a }\n", "game.oly"), &everyNameHashesTo42), "game.oly:1:1: \"game::A\" and \"game::B\" share the stable id 0x2a", oly::schema::SchemaError);
}
```

In `generator.cpp`: `--uses doubling=counting` with both plugin files and `--emit cpp-plugin=<dir>` writes doubling's
header; `--uses ghost=counting` with no `--plugin ghost` fails with `--uses names plugin ghost, which no --plugin or
--engine-plugin gives` and writes nothing; `--uses doubling` without `=` prints the usage.

- [ ] **Step 2: Run the tests to verify they fail**

Run: `./spur test -R '^schema\.'`
Expected: FAIL — `PluginSource` has no `uses`; the corpus folders fail.

- [ ] **Step 3: Implement the visibility in `mergeSchemas` and `--uses` in the generator**

`mergeSchemas` parses the plugins in order, keeping each parsed `Schema` by name; a plugin's `visible` is the schemas
of its `uses` (a name not yet parsed is the "not given before it" error at line 1 column 1 of that plugin's file); the
game's `visible` is every plugin. `checkStableIds` visits, in this order, types, events, structs, enums, resources,
actions and machines (the test above relies on structs before enums).

- [ ] **Step 4: Run the tests to verify they pass**

Run: `./spur test -R '^schema\.'`
Expected: `100% tests passed`.

- [ ] **Step 5: Update the three docs, then commit**

```bash
git add engine/schema docs/explanation/architecture/schema-and-codegen.md docs/explanation/architecture/plugins.md
git commit -m "feat(schema): let a file name the structs and enums of the namespaces it sees

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 3: C++ emission of the new declarations

**Files:**
- Modify: `engine/schema/codegen/src/cpp_emitter.cpp`, `engine/schema/codegen/include/oly/schema/cpp_emitter.hpp`
  (its comments still say "empty origin" and "Throws SchemaError when the schema declares an action or a state",
  both false since 2a: correct them)
- Test: `engine/schema/codegen/tests/cpp_emitter.cpp`
- Docs: `docs/reference/cpp/schema.md` (generated enums, structs, resources, arrays, `uint64_t`/`int64_t`),
  `docs/explanation/architecture/schema-and-codegen.md` (the "Scalar types" line that says there are no 64-bit
  integers: list `i64 u64`, and the new declarations), `CHANGELOG.md` `### Migration`

**Interfaces:**
- Consumes: Tasks 1–2 (`Field::kind`, `typeNamespace`, `arrayLength`; `Schema::enums`, `structs`, `resources`).
- Produces: the header text below; `cppFieldType(const Schema&, const Field&) -> std::string` (file-local).

- [ ] **Step 1: Write the failing tests**

```cpp
TEST_CASE("an enum and a struct are emitted first, then components and resources, each with its layout asserts") {
  const oly::schema::Schema schema = oly::schema::parseSchema(
    "enum Recipe { gear, circuit }\n"
    "struct ItemStack { item: u16, count: u16 }\n"
    "component Inventory { slots: [ItemStack; 2], recipe: Recipe, seed: u64 }\n"
    "resource Random { state: u64 }\n",
    "test.oly");

  const std::string header = oly::schema::emitCppHeader(schema);

  CHECK(header.find("#include <array>\n") != std::string::npos);
  CHECK(header.find("  enum class Recipe : uint8_t { gear, circuit };\n") != std::string::npos);
  CHECK(header.find("  struct ItemStack {\n    uint16_t item;\n    uint16_t count;\n  };\n") != std::string::npos);
  CHECK(header.find("  struct Inventory {\n    std::array<ItemStack, 2> slots;\n    Recipe recipe;\n    uint64_t seed;\n  };\n") != std::string::npos);
  CHECK(header.find("  static_assert(offsetof(Inventory, seed) == 16, ") != std::string::npos);
  CHECK(header.find("  struct Random {\n    uint64_t state;\n  };\n") != std::string::npos);
  CHECK(header.find("struct Identity<::game::Recipe>") != std::string::npos);
  CHECK(header.find("struct Identity<::game::Random>") != std::string::npos);
  CHECK(header.find("enum class Recipe") < header.find("struct ItemStack"));
  CHECK(header.find("struct ItemStack") < header.find("struct Inventory"));
}

TEST_CASE("a plugin header names a dependency's struct by its full C++ name and includes only the headers it references") {
  const oly::schema::PluginSource counting{"counting", "counting.oly", "struct Tally { hits: u32 }\n", true};
  const oly::schema::PluginSource thruster{"thruster", "thruster.oly", "struct Part { mass: f32 }\n"};
  const oly::schema::PluginSource doubling{"doubling", "doubling.oly", "component Ledger { tally: counting::Tally }\n", true, {"counting", "thruster"}};
  const oly::schema::PluginSource plugins[] = {counting, thruster, doubling};

  const std::string header = oly::schema::emitCppPluginHeader(oly::schema::mergeSchemas(plugins, "", "game.oly"));

  CHECK(header.find("#include \"oly/counting/schema.generated.hpp\"\n") != std::string::npos);
  CHECK(header.find("thruster/schema.generated.hpp") == std::string::npos);
  CHECK(header.find("    ::oly::counting::Tally tally;\n") != std::string::npos);
}

TEST_CASE("a header with no array does not include <array>") {
  CHECK(oly::schema::emitCppHeader(oly::schema::parseSchema("component A { x: u64 }\n", "test.oly")).find("<array>") == std::string::npos);
}
```

Every existing exact-text test keeps passing unchanged: a schema with no enum or struct emits what it emits today.

- [ ] **Step 2: Run the tests to verify they fail**

Run: `./spur test -R '^schema\.cpp_emitter'`
Expected: FAIL — no enum or `std::array` in the header.

- [ ] **Step 3: Emit enums, structs, resources, 64-bit fields, arrays and references**

In each namespace block: enums and structs in source order, then today's types, then resources, then events and the
machines' scope tags. `emitLayoutAsserts` runs for structs and resources too. `#include <array>` joins the prologue
when any emitted field of the header is an array. `emitCppPluginHeader` adds one `#include` per other namespace its
fields reference (`oly/<p>/` for an engine plugin), after the prologue includes.

- [ ] **Step 4: Run the tests to verify they pass**

Run: `./spur test -R '^schema\.'`
Expected: `100% tests passed`.

- [ ] **Step 5: Update `docs/reference/cpp/schema.md` and the changelog, then commit**

`CHANGELOG.md` `### Migration`: "The schema declares `struct`, `enum` and `resource`, the scalars `u64` and `i64`,
fixed arrays `[T; N]`, and fields of another namespace's struct or enum (`counting::Tally`); in C++ they are
`enum class`, plain structs, `std::array<T, N>`, `uint64_t` and `int64_t` ([Schema in C++](docs/reference/cpp/schema.md),
[The `.oly` schema language](engine/schema/format/README.md)). A game keeps working without them."

```bash
git add engine/schema docs/reference/cpp/schema.md CHANGELOG.md
git commit -m "feat(schema): emit enums, structs, resources and arrays in C++

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 4: CMake hands a plugin its dependencies' schemas

**Files:**
- Modify: `cmake/OlyPlugin.cmake` (`_oly_add_plugin_target`; a helper `oly_plugin_schema_arguments`)
- Modify: `cmake/OlyGame.cmake` (`_oly_add_game_target` passes `--uses` through the same helper)
- Modify: `engine/testing/fixture/plugins/counting/counting.oly` (`struct Tally { hits: u32, last: entity }`),
  `engine/testing/fixture/plugins/doubling/doubling.oly` (`component Ledger { tallies: [counting::Tally; 2] }`)
- Test: `engine/testing/fixture/plugins/native/plugins_test.cpp`; a case `schema_arguments` in
  `cmake/tests/plugin_order.cmake` (plugins `a` with a schema, `b` with none that depends on `a`, `c` with a schema
  that depends on `b`; `oly_plugin_schema_arguments` over `a b c` prints `--uses c=a`, commas for semicolons as the
  file does), registered in the case list of the root `CMakeLists.txt` beside `dependency_first`
- Docs: `docs/reference/cmake.md` (`oly_add_plugin` row "generated header": the dependencies' `.oly` reach
  `oly-schema` with `--uses`), `docs/how-to/write-a-plugin.md` (a plugin's `.oly` may use the structs and enums of
  its `PLUGINS`)

**Interfaces:**
- Consumes: Task 2's command line, Task 3's plugin header includes.
- Produces: `oly_plugin_schema_arguments(<outputVariable> <outputSchemas> <plugins...>)`: for the plugins in the given
  order (already an install order), the `--engine-plugin|--plugin <p>=<file>` of each plugin with a schema, then
  `--uses <p>=<q,...>` for each with a non-empty schema-bearing transitive closure (`oly_plugin_order` of its direct
  `PLUGINS`, filtered to plugins with a schema); `<outputSchemas>` lists the files, for `DEPENDS`.

- [ ] **Step 1: Write the failing test**

In `plugins_test.cpp`:

```cpp
TEST_CASE("a plugin's component holds an array of a dependency's struct, laid out as in oly-schema") {
  static_assert(sizeof(oly::doubling::Ledger) == 24 && alignof(oly::doubling::Ledger) == 4);

  oly::ecs::World world;
  const oly::ecs::Entity holder = world.spawn(oly::doubling::Ledger{{oly::counting::Tally{3, oly::ecs::NullEntity}, oly::counting::Tally{4, oly::ecs::NullEntity}}});

  const oly::doubling::Ledger& ledger = world.get<oly::doubling::Ledger>(holder);

  CHECK(ledger.tallies[1].hits == 4);
  std::string why;
  CHECK_MESSAGE(oly::ecs::checkInvariants(world, &why), why);
}
```

- [ ] **Step 2: Run the test to verify it fails**

Run: `./spur test -R '^fixture\.plugins'`
Expected: FAIL at the build — `counting::Tally` is not visible: doubling's generation got no `counting.oly`.

- [ ] **Step 3: Implement the helper and use it in both functions**

`_oly_add_plugin_target` with `SCHEMA`: `oly_plugin_order(dependencies ${PLUGIN_PLUGINS})`, then
`oly_plugin_schema_arguments(arguments schemas ${dependencies})`, then its own flag, `--uses <name>=<closure>` when
the closure is not empty, and `DEPENDS ${schemaFile} ${schemas}`. `_oly_add_game_target` replaces its inline loop's
schema part with the helper over `${plugins}`. The plugin's own header must still be the last plugin argument
(`cpp-plugin` emits it).

- [ ] **Step 4: Run the tests to verify they pass**

Run: `./spur test`
Expected: `100% tests passed` (the fixture games, the CMake script tests and the boundaries lint included).

- [ ] **Step 5: Update the two docs, then commit**

```bash
git add cmake engine/testing/fixture docs/reference/cmake.md docs/how-to/write-a-plugin.md
git commit -m "feat(cmake): pass a plugin the schemas of its dependencies

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 5: The reflection table in C++

**Files:**
- Create: `engine/runtime/core/include/oly/core/reflection.hpp`, `engine/runtime/core/src/reflection.cpp`
  (`findTypeDescriptor`, a linear search: the table holds tens of types and is read at load and by tools)
- Create: `engine/runtime/core/tests/reflection.cpp`; register it in `engine/runtime/core/tests/CMakeLists.txt`
- Modify: `engine/runtime/app/include/oly/app/schema.hpp` (declare `reflectionTable()`)
- Modify: `engine/schema/codegen/src/cpp_emitter.cpp`, `include/oly/schema/cpp_emitter.hpp`
  (`std::string emitCppReflection(const Schema&)`; `emitCpp` writes four files)
- Modify: `cmake/OlyGame.cmake` (the reflection file is an `OUTPUT` and a source of every game, every environment)
- Test: `engine/schema/codegen/tests/cpp_emitter.cpp`, `engine/schema/codegen/tests/generator.cpp` (four files),
  `engine/testing/fixture/plugins/native/plugins_test.cpp`
- Docs: `docs/reference/cpp/schema.md` (section "Reflection table"), `docs/reference/glossary.md` ("reflection table",
  "type descriptor"), `CHANGELOG.md` `### Migration`

**Interfaces:**
- Produces: the `core` types and `findTypeDescriptor` of "Decisions"; `oly::app::reflectionTable()`.

- [ ] **Step 1: Write the failing tests**

`engine/runtime/core/tests/reflection.cpp`:

```cpp
TEST_CASE("findTypeDescriptor finds a descriptor by stable id, and nothing for an unknown id") {
  constexpr oly::core::TypeDescriptor table[] = {
    {"test::A", oly::core::stableIdOf("test::A"), oly::core::DescriptorKind::Struct, 4, 4, false, {}, {}},
    {"test::B", oly::core::stableIdOf("test::B"), oly::core::DescriptorKind::Tag, 0, 1, false, {}, {}},
  };

  const oly::core::TypeDescriptor* found = oly::core::findTypeDescriptor(table, oly::core::stableIdOf("test::B"));

  CHECK(found == &table[1]);
  CHECK(oly::core::findTypeDescriptor(table, oly::core::stableIdOf("test::C")) == nullptr);
}
```

`cpp_emitter.cpp` — the reflection file names its descriptors in the order of "Decisions" and gives a struct its
padding flag:

```cpp
TEST_CASE("the reflection table lists enums and structs first, with fields, array lengths, nested ids and padding") {
  const oly::schema::Schema schema = oly::schema::parseSchema(
    "enum Recipe { gear, circuit }\n"
    "struct Pair { small: u8, large: u32 }\n"
    "component Inventory { slots: [Pair; 2], recipe: Recipe }\n"
    "tag Player\n"
    "resource Random { state: u64 }\n"
    "event Spent { amount: i64 }\n"
    "machine game { menu }\n",
    "test.oly");

  const std::string reflection = oly::schema::emitCppReflection(schema);

  CHECK(reflection.find("std::span<const core::TypeDescriptor> reflectionTable()") != std::string::npos);
  CHECK(reflection.find("{\"slots\", core::FieldType::Struct, 0, 2, 0x") != std::string::npos);
  CHECK(reflection.find("{\"recipe\", core::FieldType::Enum, 16, 0, 0x") != std::string::npos);
  CHECK(reflection.find("\"gear\", \"circuit\"") != std::string::npos);
  CHECK(reflection.find("\"game::Recipe\"") < reflection.find("\"game::Pair\""));
  CHECK(reflection.find("\"game::Pair\"") < reflection.find("\"game::Inventory\""));
  CHECK(reflection.find("\"game::Inventory\"") < reflection.find("\"game::Player\""));
  CHECK(reflection.find("\"game::Player\"") < reflection.find("\"game::Random\""));
  CHECK(reflection.find("\"game::Random\"") < reflection.find("\"game::Spent\""));
  CHECK(reflection.find("\"game::Spent\"") < reflection.find("\"game::game#scope\""));
  CHECK(reflection.find("core::DescriptorKind::Struct, 8, 4, true,") != std::string::npos);
}
```

(The exact spelling of an entry is the implementer's; these `find`s pin the facts. Keep them true to what is
emitted.)

`plugins_test.cpp`:

```cpp
TEST_CASE("the game's reflection table describes a plugin type that holds a dependency's struct") {
  const std::span<const oly::core::TypeDescriptor> table = oly::app::reflectionTable();

  const oly::core::TypeDescriptor* ledger = oly::core::findTypeDescriptor(table, oly::core::stableIdOf("doubling::Ledger"));
  const oly::core::TypeDescriptor* tally = oly::core::findTypeDescriptor(table, oly::core::stableIdOf("counting::Tally"));

  REQUIRE(ledger != nullptr);
  REQUIRE(tally != nullptr);
  CHECK(ledger->kind == oly::core::DescriptorKind::Component);
  CHECK(ledger->size == sizeof(oly::doubling::Ledger));
  REQUIRE(ledger->fields.size() == 1);
  CHECK(ledger->fields[0].type == oly::core::FieldType::Struct);
  CHECK(ledger->fields[0].arrayLength == 2);
  CHECK(ledger->fields[0].typeId == tally->stableId);
  CHECK(tally->fields[1].type == oly::core::FieldType::Entity);
  CHECK(tally->fields[1].offset == offsetof(oly::counting::Tally, last));
}
```

- [ ] **Step 2: Run the tests to verify they fail**

Run: `./spur test -R '^(core\.reflection|schema\.|fixture\.plugins)'`
Expected: FAIL — `oly/core/reflection.hpp` does not exist.

- [ ] **Step 3: Implement the core types, the emitter and the CMake output**

The generated file includes `oly/app/schema.hpp` and `oly/core/reflection.hpp` only (not the schema header); its
arrays live in an anonymous namespace, named by position (`fields0`, `values3`); `reflectionTable()` returns the
`types` array, or `{}` for an empty schema. `generator.cpp`'s test of `--emit cpp` expects four files.

- [ ] **Step 4: Run the tests to verify they pass**

Run: `./spur test`
Expected: `100% tests passed`.

- [ ] **Step 5: Docs and changelog, then commit**

`CHANGELOG.md` `### Migration`: "`oly::app::reflectionTable()` describes every type of the game's schema as
`core::TypeDescriptor` data: qualified name, stable id, kind, size, alignment, padding, fields and enum values
([Schema in C++](docs/reference/cpp/schema.md#reflection-table)). `oly_add_game` compiles it from
`schema_reflection.generated.cpp`. A game keeps working without it."

```bash
git add engine cmake docs CHANGELOG.md
git commit -m "feat(schema): generate the reflection table

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 6: The reflection table through the C API

**Files:**
- Modify: `engine/runtime/capi/include/oly/capi/c_api.h`, `engine/runtime/capi/src/c_api.cpp`
- Modify: `engine/runtime/capi/tests/test_schema_registry.cpp` (a hand-written table: `capitest::CapiPair { small:
  u8, large: u32 }` as a struct with padding, `capitest::CapiMode { calm, angry }` as an enum, and the existing
  `capitest::CapiIdentified` as a component), `engine/runtime/capi/tests/contract_death.cpp` (an empty table: every
  binary that links `capi` now defines `reflectionTable()`, like `schemaEvents()`; a game gets it generated),
  `engine/runtime/capi/tests/test_ids.h` (`CAPI_TEST_STRUCT_PAIR` and `CAPI_TEST_ENUM_MODE`, 64-bit literals
  `static_assert`ed in `test_schema_registry.cpp` like the others)
- Test: `engine/runtime/capi/tests/c_api.cpp`, `engine/runtime/capi/tests/foreign_client.c` (one call from C)
- Docs: `docs/reference/c-api.md` (section "Reflection"), `CHANGELOG.md` `### Migration`

**Interfaces:**
- Consumes: Task 5's `reflectionTable()` and `findTypeDescriptor`.
- Produces: the C API of "Decisions".

- [ ] **Step 1: Write the failing tests**

```cpp
TEST_CASE("olyReflectionFind gives the index of a type, and the calls read its descriptor") {
  const uint32_t pair = olyReflectionFind(low(CAPI_TEST_STRUCT_PAIR), high(CAPI_TEST_STRUCT_PAIR));

  REQUIRE(pair != OLY_UNRESOLVED);
  CHECK(std::string_view(olyReflectionName(pair)) == "capitest::CapiPair");
  CHECK(olyReflectionKind(pair) == OLY_DESCRIPTOR_STRUCT);
  CHECK(olyReflectionSize(pair) == 8);
  CHECK(olyReflectionAlignment(pair) == 4);
  REQUIRE(olyReflectionFieldCount(pair) == 2);
  CHECK(std::string_view(olyReflectionFieldName(pair, 1)) == "large");

  OlyFieldDescriptor large{};
  olyReflectionField(pair, 1, &large);

  CHECK(large.type == OLY_FIELD_U32);
  CHECK(large.offset == 4);
  CHECK(large.arrayLength == 0);
  CHECK(large.typeIdLow == 0);
  CHECK(large.typeIdHigh == 0);
}

TEST_CASE("an enum's value names are read in order, and an unknown stable id is unresolved") {
  const uint32_t mode = olyReflectionFind(low(CAPI_TEST_ENUM_MODE), high(CAPI_TEST_ENUM_MODE));

  REQUIRE(olyReflectionEnumValueCount(mode) == 2);
  CHECK(std::string_view(olyReflectionEnumValueName(mode, 0)) == "calm");
  CHECK(std::string_view(olyReflectionEnumValueName(mode, 1)) == "angry");
  CHECK(olyReflectionFind(low(CAPI_TEST_UNKNOWN), high(CAPI_TEST_UNKNOWN)) == OLY_UNRESOLVED);
}
```

(`low` and `high` are `c_api.cpp`'s helpers.) In `foreign_client.c`, one `olyReflectionCount() > 0` check in the
file's style.

- [ ] **Step 2: Run the tests to verify they fail**

Run: `./spur test -R '^capi\.'`
Expected: FAIL — `olyReflectionFind` is undeclared.

- [ ] **Step 3: Implement the calls**

Each call reads `oly::app::reflectionTable()`; `olyReflectionFind` uses `findTypeDescriptor` and returns the index;
the `const char*` calls return `name.data()` (NUL-terminated by "Decisions"). `static_assert` the `OLY_DESCRIPTOR_*`
and `OLY_FIELD_*` values against the core enums beside the `OLY_ACTION_*` one.

- [ ] **Step 4: Run the tests to verify they pass**

Run: `./spur test -R '^capi\.'`
Expected: `100% tests passed`.

- [ ] **Step 5: Docs and changelog, then commit**

`CHANGELOG.md` `### Migration`: "`olyReflectionFind`, `olyReflectionName`, `olyReflectionKind`, `olyReflectionSize`,
`olyReflectionAlignment`, `olyReflectionFieldCount`, `olyReflectionFieldName`, `olyReflectionField`,
`olyReflectionEnumValueCount`, `olyReflectionEnumValueName` and `olyReflectionCount` read the reflection table from
another language ([C API](docs/reference/c-api.md#reflection)). A client keeps working without them." `### Breaking`:
"A hand-written schema registry also defines `oly::app::reflectionTable()`, which the C API reads; return `{}` for a
registry with no reflected type ([C API](docs/reference/c-api.md#reflection))."

```bash
git add engine/runtime/capi docs/reference/c-api.md CHANGELOG.md
git commit -m "feat(capi): read the reflection table

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 7: TypeScript emission of the new declarations

**Files:**
- Modify: `engine/environments/web/clients/typescript/codegen/src/typescript_emitter.cpp`
- Test: `engine/environments/web/clients/typescript/codegen/tests/typescript_emitter.cpp`

**Interfaces:**
- Consumes: Tasks 1–2's schema model.
- Produces: generated modules that call Task 8's constructors: `enumType("game::Recipe", 0x…n, "u8", ["gear",
  "circuit"])`, `structType("game::ItemStack", 0x…n, { item: "u16", count: "u16" }, { size: 4, alignment: 2,
  offsets: { item: 0, count: 2 } })`, `resourceType(...)` like `structType`, a field `slots: arrayOf(ItemStack, 16)`,
  `recipe: Recipe`, a foreign field `tally: $counting.Tally` with `import * as $counting from
  "./counting.generated.js";`. The constructors join `unavailableNames`.

- [ ] **Step 1: Write the failing tests**

```cpp
TEST_CASE("enums and structs come first, and a field names its struct, its enum or an array of them") {
  const oly::schema::Schema schema = oly::schema::parseSchema(
    "enum Recipe { gear, circuit }\n"
    "struct ItemStack { item: u16, count: u16 }\n"
    "component Inventory { slots: [ItemStack; 2], recipe: Recipe, seed: u64 }\n"
    "resource Random { state: u64 }\n",
    "test.oly");

  const std::string module = moduleOf(schema, "game");

  CHECK(module.find("import { arrayOf, componentType, enumType, namespaceOf, resourceType, structType } from \"@oly/core/generated\";\n") != std::string::npos);
  CHECK(module.find("export const Recipe = enumType(\"game::Recipe\", ") != std::string::npos);
  CHECK(module.find(", \"u8\", [\"gear\", \"circuit\"]);\n") != std::string::npos);
  CHECK(module.find("{ slots: arrayOf(ItemStack, 2), recipe: Recipe, seed: \"u64\" }, { size: 24, alignment: 8, offsets: { slots: 0, recipe: 8, seed: 16 } }") != std::string::npos);
  CHECK(module.find("export const Random = resourceType(") != std::string::npos);
  CHECK(module.find("export const Recipe") < module.find("export const ItemStack"));
  CHECK(module.find("export const ItemStack") < module.find("export const Inventory"));
  CHECK(module.find("namespaceOf(\"game\", [Recipe, ItemStack, Inventory, Random]);\n") != std::string::npos);
}

TEST_CASE("a field of another namespace imports that namespace's module under $<namespace>") {
  const oly::schema::PluginSource counting{"counting", "counting.oly", "struct Tally { hits: u32 }\n", true};
  const oly::schema::PluginSource plugins[] = {counting};

  const std::string module = moduleOf(oly::schema::mergeSchemas(plugins, "component Board { tally: counting::Tally }\n", "game.oly"), "game");

  CHECK(module.find("import * as $counting from \"./counting.generated.js\";\n") != std::string::npos);
  CHECK(module.find("{ tally: $counting.Tally }") != std::string::npos);
}
```

The existing exact-text test keeps passing: a schema with no new declaration emits what it emits today.

- [ ] **Step 2: Run the tests to verify they fail**

Run: `./spur test -R '^schema_typescript\.'`
Expected: FAIL.

- [ ] **Step 3: Implement the emission**

Constant order inside `namespaceOf`: enums and structs in source order, then today's order with resources after the
components and tags. Cross-namespace imports come after the `@oly/core/generated` import, one per namespace, sorted
by name.

- [ ] **Step 4: Run the tests to verify they pass**

Run: `./spur test -R '^schema_typescript\.'`
Expected: `100% tests passed`.

- [ ] **Step 5: Commit**

```bash
git add engine/environments/web/clients/typescript/codegen
git commit -m "feat(schema): emit enums, structs, resources and arrays in TypeScript

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 8: The TypeScript client reads and writes the new field types

**Files:**
- Modify: `engine/environments/web/clients/typescript/core/src/layout.ts` (`ScalarType`, `FieldLayout` with
  `spec: FieldSpec`), `schema.ts` (the types of "Decisions"; `ValueOf`, `ValueInput`), `generated.ts` (constructors),
  `bridge.ts` (`Heap.u64`, `Heap.i64`; `readBigScalar`, `writeBigScalar`), `fields.ts` (views), `values.ts`
  (recursive `writeValue`, `readValue`, `assertKnownFields`), `world.ts`, `query.ts`, `context.ts`,
  `system_context.ts`, `direct_context.ts`, `event_batch.ts` (use `readValue` and `ValueInput`), `index.ts` (exports)
- Modify: `engine/testing/fixture/fixture.oly`: add
  ```
  enum Recipe { gear, circuit, motor }
  struct ItemStack { item: u16, count: u16 }
  struct Pair { small: u8, large: u32 }
  component Inventory { slots: [ItemStack; 16], recipe: Recipe, seed: u64, after: u32 }
  component Wallet { coins: u64, debt: i64, pair: Pair, crew: [entity; 2] }
  event Paid { coins: u64, pair: Pair }
  resource Bank { total: u64 }
  component Board { tally: counting::Tally }
  ```
  (the game sees `counting` through `doubling`; check the C++ fixture `systems.cpp` still compiles)
- Test: `engine/environments/web/clients/typescript/core/tests/unit/generated.test.ts`,
  `engine/testing/tests/wasm/world.test.ts`, `query.test.ts`, `events.test.ts`, `fixture.ts` (exports)
- Docs: `docs/reference/typescript/schema.md` (new types, `bigint`, the allocation per read of a 64-bit field, views
  of structs and arrays; line 39 "no 64-bit integers" goes), `docs/reference/typescript/queries.md` and
  `world-and-entities.md` where they describe a field view or a value, `CHANGELOG.md`

**Interfaces:**
- Consumes: Task 7's generated modules (regenerated by `./spur ts`).
- Produces: the TS types, constructors, values and views of "Decisions"; `readValue(heap, layout, address)`.

- [ ] **Step 1: Write the failing tests**

`world.test.ts`:

```ts
test("a u64 above 2^53, an i64 below zero and a struct round-trip through add and get", async () => {
  const { runtime } = await loadFixture();
  const world = runtime.createWorld();
  const entity = world.spawn([Wallet], { "game::Wallet": { coins: 2n ** 64n - 1n, debt: -(2n ** 62n), pair: { small: 7, large: 70000 } } });

  const wallet = world.get(entity, Wallet);

  assert.equal(wallet.coins, 2n ** 64n - 1n);
  assert.equal(wallet.debt, -(2n ** 62n));
  assert.deepEqual(wallet.pair, { small: 7, large: 70000 });
  assert.equal(world.checkInvariants(), null);
  world.dispose();
});

test("an array value shorter than its field writes zero for the rest, and a longer one is refused", async () => {
  const { runtime } = await loadFixture();
  const world = runtime.createWorld();
  const entity = world.spawn([Inventory], { "game::Inventory": { slots: [{ item: 1, count: 2 }], recipe: Recipe.values.motor } });

  const inventory = world.get(entity, Inventory);

  assert.equal(inventory.slots.length, 16);
  assert.deepEqual(inventory.slots[0], { item: 1, count: 2 });
  assert.deepEqual(inventory.slots[15], { item: 0, count: 0 });
  assert.equal(inventory.recipe, 2);
  assert.throws(
    () => world.set(entity, Inventory, { slots: Array.from({ length: 17 }, () => ({ item: 0, count: 0 })) }),
    (error: unknown) => error instanceof ContractError && /type=game::Inventory/.test(error.message) && /slots/.test(error.message),
  );
  assert.equal(world.checkInvariants(), null);
  world.dispose();
});

test("a write leaves the padding of a struct zero", async () => {
  const { runtime } = await loadFixture();
  const world = runtime.createWorld();
  const entity = world.spawn([Wallet], { "game::Wallet": { pair: { small: 255, large: 1 } } });

  const bytes = bytesOfComponent(runtime, world, entity, Wallet);

  assert.deepEqual([...bytes.subarray(Wallet.layout.fields[2]!.offset + 1, Wallet.layout.fields[2]!.offset + 4)], [0, 0, 0]);
  assert.equal(world.checkInvariants(), null);
  world.dispose();
});
```

`bytesOfComponent` is a helper of `fixture.ts` that reads `olyComponentGet` through `moduleOf(runtime)` (add it; it
is test support, not API).

`query.test.ts`:

With the file's `withWorld` helper:

```ts
test("writing the last element of an array through a view changes nothing else", () => {
  withWorld((world) => {
    const rows = [0, 1, 2].map((index) => world.spawn([Inventory], { "game::Inventory": { after: 100 + index } }));

    world.query({ write: [Inventory] }).eachBlock((block) => {
      block.write(Inventory).slots.at(15).count.set(1, 9);
    });

    assert.equal(world.get(rows[1]!, Inventory).slots[15]!.count, 9);
    assert.equal(world.get(rows[0]!, Inventory).slots[15]!.count, 0);
    assert.equal(world.get(rows[2]!, Inventory).slots[15]!.count, 0);
    assert.equal(world.get(rows[1]!, Inventory).after, 101);
    assert.throws(
      () => world.query({ write: [Inventory] }).eachBlock((block) => block.write(Inventory).slots.at(16)),
      (error: unknown) => error instanceof ContractError && /slots/.test(error.message) && /16/.test(error.message),
    );
  });
});

test("a u64 view reads and writes a bigint", () => {
  withWorld((world) => {
    const entity = world.spawn([Wallet], { "game::Wallet": { coins: 2n ** 63n } });
    let read = 0n;

    world.query({ write: [Wallet] }).eachBlock((block) => {
      const wallet = block.write(Wallet);
      read = wallet.coins.get(0);
      wallet.coins.set(0, 2n ** 64n - 1n);
    });

    assert.equal(read, 2n ** 63n);
    assert.equal(world.get(entity, Wallet).coins, 2n ** 64n - 1n);
  });
});
```

`events.test.ts`: an event `Paid` emitted with `{ coins: 2n ** 64n - 1n, pair: { small: 1, large: 2 } }` reaches a
script handler whose view reads the same values.

`generated.test.ts`: `enumType("t::E", 1n, "u8", ["a", "b"]).values.b === 1`; `arrayOf("u8", 4)` has `kind: "array"`
and `length: 4`; `structType` freezes its layout like `componentType`.

- [ ] **Step 2: Run the tests to verify they fail**

Run: `./spur games-test -R '^ts\.'`
Expected: FAIL — `Wallet`, `Inventory`, `Recipe` are not exported by the generated module until Step 3's types
compile; `tsc` reports the missing constructors.

- [ ] **Step 3: Implement**

`layoutOf` builds each `FieldLayout` with its `spec`; `makeView` walks the spec: a scalar is today's field class (two
new classes for `u64`/`i64`), an enum is the field class of its storage, a struct is `makeView` of its layout at the
field's address, an array builds `length` element views at `address + index * elementSize`. `writeValue` and
`readValue` walk the same spec, so the struct and array rules live in one place. `valueCapacity` keeps using each
type's size.

- [ ] **Step 4: Run the tests to verify they pass**

Run: `./spur games-test`
Expected: `100% tests passed`.

- [ ] **Step 5: Docs and changelog, then commit**

`CHANGELOG.md`: under `### Breaking` (`FieldLayout` is exported by `index.ts`), "`Fields`, `FieldLayout` and
`ValueOf` describe struct, enum and array fields: `FieldLayout.type` becomes `FieldLayout.spec` (a `FieldSpec`), and
code that read `layout.fields[i].type` as a `ScalarType` checks `typeof spec === "string"` first ([Schema in
TypeScript](docs/reference/typescript/schema.md))." Under
`### Migration`, "In TypeScript, `u64` and `i64` fields are `bigint`, an enum is its index (`Recipe.values.motor`), a
struct field is an object and an array field an array; their views are `BigReadField`, nested views and `ArrayView`
([Schema in TypeScript](docs/reference/typescript/schema.md)). A game keeps working without them."

```bash
git add engine/environments/web/clients/typescript/core engine/testing docs/reference/typescript CHANGELOG.md
git commit -m "feat(ts): read and write structs, enums, arrays and 64-bit fields

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 9: The TypeScript load check compares types field by field

**Files:**
- Modify: `engine/environments/web/clients/typescript/core/src/module.ts` (the `_olyReflection*` exports),
  `runtime.ts` (`resolveNamespaces` compares through the table), `bridge.ts` if a C-string reader helps (a
  `TextDecoder` over `HEAPU8` up to the NUL)
- Create: `engine/testing/fixture/schemas/renamed_field.oly` (`component Position { x: f32, z: f32 }`),
  `reordered_enum.oly` (`enum Recipe { circuit, gear, motor }`), `moved_field.oly` (`component Wallet { debt: i64,
  coins: u64, pair: Pair, crew: [entity; 2] }` with `struct Pair { small: u8, large: u32 }` above it)
- Test: `engine/testing/tests/wasm/load.test.ts`
- Docs: `docs/reference/limits.md` (line "The TS load check compares size and alignment, not field names" goes; a new
  line "TS cannot read or write a `resource`: its descriptor reaches TS for the load check only"),
  `docs/explanation/architecture/schema-and-codegen.md` (the "Stable id" bullet: `loadRuntime` compares each type's
  fields and an enum's values), `CHANGELOG.md` `### Breaking`

**Interfaces:**
- Consumes: Task 6's C API; Task 8's descriptors.
- Produces: the messages of "Decisions".

- [ ] **Step 1: Write the failing tests**

```ts
test("a field renamed at the same size is named with both fields", async () => {
  await assert.rejects(
    loadRuntime(fixtureFactory(), [renamedFieldNamespace]),
    (error: unknown) => error instanceof SchemaMismatchError && /type=game::Position: field 1: y f32 at 4 in WASM, z f32 at 4 in TS/.test(error.message),
  );
});

test("an enum whose values are reordered is named with both lists", async () => {
  await assert.rejects(
    loadRuntime(fixtureFactory(), [reorderedEnumNamespace]),
    (error: unknown) => error instanceof SchemaMismatchError && /enum=game::Recipe: values gear, circuit, motor in WASM, circuit, gear, motor in TS/.test(error.message),
  );
});

test("two fields swapped at the same size are named", async () => {
  await assert.rejects(
    loadRuntime(fixtureFactory(), [movedFieldNamespace]),
    (error: unknown) => error instanceof SchemaMismatchError && /type=game::Wallet: field 0: coins u64 at 0 in WASM, debt i64 at 0 in TS/.test(error.message),
  );
});

test("the fixture's structs, enums and resources load with the module", async () => {
  const runtime = await loadRuntime(fixtureFactory(), [game]);

  assert.ok(game.structs.some((struct) => struct.name === "game::ItemStack"));
  assert.ok(game.enums.some((enumeration) => enumeration.name === "game::Recipe"));
  assert.ok(game.resources.some((resource) => resource.name === "game::Bank"));
  assert.ok(runtime);
});
```

The existing "a type with another layout is named with both sizes" test keeps its message. The prefix of a problem is
the descriptor's kind: `type=` for components and tags (as today), `event=`, `struct=`, `enum=`, `resource=`.

- [ ] **Step 2: Run the tests to verify they fail**

Run: `./spur games-test -R '^ts\.testing'`
Expected: FAIL — the renamed field loads.

- [ ] **Step 3: Implement the comparison**

For each descriptor of a namespace (types, events, structs, enums, resources): `olyReflectionFind`; a missing one is
today's "declares no such …" problem; then kind, size and alignment; then field count and each field in order; then an
enum's values. A component's and an event's id still come from `olyResolveComponent` and `olyResolveEvent`.

- [ ] **Step 4: Run the tests to verify they pass**

Run: `./spur games-test`
Expected: `100% tests passed`.

- [ ] **Step 5: Docs and changelog, then commit**

`CHANGELOG.md` `### Breaking`: "`loadRuntime` compares each imported type field by field (name, type, offset, array
length) and an enum's values in order, and rejects with `SchemaMismatchError` a module whose field differs at the same
size, which it used to load ([Schema in TypeScript](docs/reference/typescript/schema.md))."

```bash
git add engine/environments/web/clients/typescript/core engine/testing docs CHANGELOG.md
git commit -m "feat(ts): check each imported type field by field at load

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 10: `camera2d::Camera` is a schema resource

**Files:**
- Modify: `plugins/camera2d/camera2d.oly`, `plugins/camera2d/native/include/oly/camera2d/plugin.hpp` (the struct
  goes; the header includes `oly/camera2d/schema.generated.hpp`), `plugins/camera2d/native/src/plugin.cpp`
- Test: `plugins/camera2d/native/tests/camera.cpp`
- Docs: `docs/explanation/architecture/plugins.md#camera2d` (the camera is `resource Camera` in `camera2d.oly`),
  `CHANGELOG.md` (the existing `camera2d` Migration line: "the resource `camera2d::Camera { x, y, zoom }`, declared in
  `camera2d.oly`", and a `### Breaking` line only if a game could write `Camera{}` and expect zoom 1 — it could:
  "`camera2d::Camera{}` is all zeros; write `Camera{x, y, 1.0f}`")

**Interfaces:**
- Produces: `oly::camera2d::Camera` from the generated header, with `Identity` and a reflection descriptor.

- [ ] **Step 1: Write the failing test**

With the file's `Fixture` (it installs the plugin, declares the actions and runs the first frame):

```cpp
TEST_CASE("the camera is a schema resource with a stable id, inserted at zoom 1") {
  static_assert(oly::core::HasIdentity<oly::camera2d::Camera>);

  Fixture fixture;

  CHECK(oly::core::Identity<oly::camera2d::Camera>::qualifiedName == "camera2d::Camera");
  CHECK(fixture.camera().zoom == 1.0f);
  CHECK_INVARIANTS(fixture.world);
}
```

- [ ] **Step 2: Run the test to verify it fails**

Run: `./spur test -R 'camera2d'`
Expected: FAIL — `Camera` has no `Identity`.

- [ ] **Step 3: Move the struct into `camera2d.oly` and insert `Camera{0.0f, 0.0f, 1.0f}`**

- [ ] **Step 4: Run the tests to verify they pass**

Run: `./spur test`, then the Enxame command of Global Constraints (the Enxame sets the camera in `scenario.cpp`).
Expected: `100% tests passed` in both.

- [ ] **Step 5: Commit**

```bash
git add plugins/camera2d docs CHANGELOG.md
git commit -m "feat(camera2d): declare the camera as a schema resource

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 11: The Enxame's random generator is `resource Random { state: u64 }`

**Files:**
- Modify: `games/enxame/enxame.oly` (`resource Random { state: u64 }`)
- Modify: `games/enxame/core/random.hpp` (free functions of "Decisions"), `games/enxame/core/tile_map.hpp`,
  `tile_map.cpp` (`uint64_t& randomState`)
- Modify: every `Random` user: `games/enxame/native/scenario.cpp`, `horde.cpp`, `status.cpp`, `waves.cpp`,
  `systems.hpp` (`Res<game::Random>`), and `games/enxame/tests/unit.cpp`
- Test: `games/enxame/tests/unit.cpp`

**Interfaces:**
- Consumes: Task 3's resources.
- Produces: `game::Random`; `enxame::nextU64(uint64_t&)` and its three siblings.

- [ ] **Step 1: Write the failing test**

Rewrite the two SplitMix64 checks of `unit.cpp` (`Random(0)`) over the free functions, same expected values:

```cpp
uint64_t state = 0;
const uint64_t first = enxame::nextU64(state);
const uint64_t second = enxame::nextU64(state);

check(first == 0xe220a8397b1dcdafull, "nextU64 from state 0: first value is SplitMix64's");
check(second == 0x6e789e6aa1b965f4ull, "nextU64 from state 0: second value is SplitMix64's");
```

and the same for the test that compares two generators seeded with 7 (`unit.cpp`, the `full` and `none` case).

- [ ] **Step 2: Run the Enxame tests to verify they fail**

Run: `./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'`
Expected: FAIL at the build — `enxame::nextU64` does not exist.

- [ ] **Step 3: Implement**

`scenario.cpp` inserts `game::Random{info.seed}` and passes `world.resource<game::Random>().state` to
`TileMap::generate`; each system takes `oly::app::Res<game::Random>` and calls the free functions on `random->state`.
The order of the calls does not change, so the sequence does not.

- [ ] **Step 4: Run the Enxame tests to verify they pass**

Run: `./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'`
Expected: `100% tests passed`, every `enxame.hash.*` and `enxame.replay_determinism` value unchanged.

- [ ] **Step 5: Commit**

```bash
git add games/enxame
git commit -m "refactor(enxame): keep the random state in a schema resource

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

### Task 12: Close plan 2b

**Files:**
- Modify: `docs/reference/glossary.md` (struct, enum and resource of the schema, if Task 5 did not add them), any page
  the link checker or a search for `no 64-bit`, `BigInt`, `size and alignment` points to
- Modify: `docs/superpowers/specs/2026-11-27-phase2-reflection-plugins-design.md`: none. The two moves to 2c live in
  this plan's "Decisions"; plan 2c reads them.

- [ ] **Step 1: Search for stale text**

Run: `git grep -n -e "no 64-bit" -e "would require .BigInt" -e "compares size and alignment, not field names" -- docs engine CHANGELOG.md`
Expected: no line outside `docs/superpowers/`.

- [ ] **Step 2: Run every suite**

Run, each to its expected end of Global Constraints: `./spur test`, `./spur games-test`, `./spur native-games-test`,
`./spur windows-test`, `./spur consumer-test`, the Enxame command, and the format check.

- [ ] **Step 3: Commit what Step 1 changed**

```bash
git add docs CHANGELOG.md
git commit -m "docs: describe the schema's structs, enums, resources and reflection table

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```
