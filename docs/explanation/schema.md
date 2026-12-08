# Schema

[Docs](../README.md#explanation)

A game declares its data once, in a `<game>.oly` file: components, tags, events, actions, machines, resources, structs, enums and assets. The build generates the C++ types and, for a web game, the TypeScript modules from it. This page explains why the data has one declaration for every language, why the schema fixes the memory layout, and why each declaration has a name that never changes between builds.

The language itself (grammar, field types, naming rules, layout rules) is in [The `.oly` schema language](../../engine/schema/format/README.md). What a game relies on from the schema is in [Schema](../reference/contract/schema.md).

## One declaration for every language

A component is a block of bytes in a column of the `World`. C++ reads it as a struct; TypeScript reads it through typed-array views over WASM memory. If the two sides disagree by one byte of padding, every field after it reads the wrong value, and nothing crashes.

The schema removes that failure. `oly-schema`, a C++ program, parses the schema, lays it out and computes each type's size, alignment and field offsets once. Every emitter writes the same numbers: the C++ header carries `static_assert`s on `sizeof`, `alignof` and `offsetof`, and the TypeScript client compares each type it imports against the WASM module's reflection table when it loads. No client computes a layout of its own, so no two clients can compute it differently.

The schema is a neutral file, not code in one of the languages. An earlier version declared the schema in TypeScript, which meant a C++-only game needed Node to build. With a `.oly` file and a generator in C++, a desktop game needs nothing but its compiler, and adding a client language is one more emitter, not a second description of the data.

## A column of structs

Each archetype stores one column per component, and each element of a column is the whole struct. This is a structure of arrays across components and an array of structs inside one component.

The split across components is what makes a query cheap ([The ECS model](ecs-model.md)): a system that reads `Position` walks only the `Position` column and never pulls `Health` into the cache. The struct inside a column is a trade-off kept on purpose. Splitting every field into its own column would change the table and the query API for a gain that no measurement has asked for yet; TypeScript pays for it with a stride in its views, which the generated accessors hide.

So the way to keep a hot loop small is to split data that different systems read into different components, not to split fields. The schema keeps fields in declaration order with natural alignment, so field order decides padding too: `{ a: u8, b: f64, c: i16 }` takes 24 bytes, and `{ b: f64, c: i16, a: u8 }` takes 16.

## Names that do not depend on the build

Inside one process, the engine names a type by a dense number: `ComponentId` for components, and the same pattern for actions, machines, events and resources. Dense numbers index arrays and bitsets, which is what the hot paths need. They are also assigned in registration order, so they differ between two builds with different plugins.

Anything that leaves the process (a save, a TypeScript client, a plugin binary built apart from the game) needs a name that does not move. That name is the **stable id**: a 64-bit FNV-1a hash of the declaration's qualified name, such as `game::Health` or `physics2d::Body`. It is the same in every build, compiler and environment, because it is computed from text the schema writes, not from a C++ type name that GCC and Clang spell differently.

The engine keeps both. Dense ids stay internal, and the stable id is mapped to the dense id once, when the process registers the type. The cost is that a declaration's name is its identity: renaming a type or moving it to another namespace gives it a new stable id, and an old save no longer recognises it.

## Namespaces

Each `.oly` file is one namespace: `game` for the game, the plugin's name for a plugin, `app` for the engine's own declarations. Two plugins that do not know each other may both declare a `Body`, and a game may add a plugin of its own whose names collide with nothing. A file sees the namespaces it depends on and no others, so a reference to another plugin's struct is either declared in the build or refused by `oly-schema`.

Declaration order still matters inside the merged schema. The engine's declarations come first, then each plugin's in install order, then the game's; that order is the dispatch order of events ([Events](events.md)). A `ComponentId` does not follow it: a component takes its number the first time the process uses it.

## What the schema reflects

The schema is also the engine's description of the data at run time. `oly-schema` writes a reflection table: for every type, its qualified name, stable id, size, alignment and fields. The save, the inspector and the TypeScript load check read that table instead of per-type code.

Only what a `.oly` declares is reflected. Registering C++ types by macro was rejected because it gives a type two descriptions that can drift, and TypeScript would see only half of them. The consequence for a game is that state it wants to save or inspect lives in the schema, and behaviour lives in free functions over it ([Save and reflection](save-and-reflection.md)).

## Assets and handles

An asset (an atlas, a sound, a chunk of a map) is not plain data: its loader makes it, with pixels or vectors of any length, so it has no layout the schema could fix. The `.oly` gives it what every reflected type has, a qualified name and a stable id (`asset Atlas`), and the game writes its C++ type. What sits in a component is a handle, `handle<Atlas>`: a slot and a generation, 8 bytes, trivially copyable, so a component that holds one still moves by `memcpy` and enters the reflection table with its own field kind. The handle names its asset type, so a handle to an atlas cannot be read as a handle to a sound.

A handle's bytes mean something to the C++ asset server of one process only. TypeScript therefore checks a handle field's size and offset at load and neither reads nor writes it.

64-bit integers are a TypeScript cost to know about: a `u64` or `i64` field reads as a `bigint`, and each read allocates. They suit fields off the hot path, such as a seed.

## See also

- [Schema](../reference/contract/schema.md), [Schema in C++](../reference/cpp/schema.md), [Schema in TypeScript](../reference/typescript/schema.md)
- [Schema, `oly-schema` and each game's WASM module](architecture/schema-and-codegen.md): how the generator and the build work
