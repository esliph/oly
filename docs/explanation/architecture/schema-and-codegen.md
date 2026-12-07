# Schema, `oly-schema` and each game's WASM module

[Docs](../../README.md#explanation) · [Oly architecture](README.md)

Code in `engine/schema/` (the format, its corpus and the generator) and `engine/environments/web/clients/typescript/codegen/` (the TypeScript emitter). The language is specified in [The `.oly` schema language](../../../engine/schema/format/README.md); why the data has one declaration for every language is in [Schema](../schema.md).

## The `.oly` files

A game declares its data in `<game>.oly`, the single source of the data layout for every environment and language. Three kinds of file are merged into one schema:

- `engine/runtime/app/app.oly`, namespace `app`: the engine's own declarations (`app::Clock`, the engine's part of a save). Every file may name it.
- one file per plugin with a schema, namespace the plugin's name;
- the game's file, namespace `game`.

A file is one namespace, and a name is unique inside its file across every kind of declaration; the same short name may appear in two namespaces. A plugin's file may name the namespaces of the plugins it uses, directly or transitively; the game's file may name those of every plugin it turns on. A file may declare components, tags, events, actions, machines, resources, structs and enums. Fields take natural alignment in declaration order; a component becomes a plain struct, and its column stores structs (SoA across components, AoS inside a component).

## `oly-schema`

`oly-schema` (`engine/schema/codegen/`) is a C++ executable:

```
usage: oly-schema [<game.oly>] [--app <file.oly>] [--plugin <name>=<file.oly> ...] [--engine-plugin <name>=<file.oly> ...] [--uses <name>=<name>[,<name>...] ...] --emit <emitter>=<target> [--emit <emitter>=<target> ...]
```

- It parses, validates, lays out and computes the stable ids once. Every client gets the same layout and the same ids, because no client computes them.
- The order of the `--plugin` and `--engine-plugin` arguments is the install order. `--engine-plugin` marks an engine plugin, whose C++ namespace is `oly::<name>`; the qualified name never carries `oly::`, so a plugin's stable ids do not depend on which kind it is. `--uses <name>=<other>[,<other>...]` lists, for a plugin given before, every plugin whose namespace its file may name; CMake passes the transitive closure.
- An emitter turns the schema into the code of one language: `cpp` (the game's files), `cpp-plugin` (a plugin's header) and `ts`. The C++ emitters are part of the core, since C++ is the engine language and not a client. A client's emitter lives in its environment folder and registers itself into `oly-schema` when linked (`registerEmitter`). Adding a language is one folder and one `add_subdirectory`; the generator core does not change.
- Errors report `<file>:<line>:<column>: <message>`, only the first, and the build fails without writing any file: `oly-schema` reads every input before writing anything.

## The merge

`mergeSchemas` parses each file with its own validation, then merges them: `app`, the plugins in install order, then the game. That order is the event dispatch order. A `ComponentId` is not: it is assigned at the first `componentId<T>()` of a process (`oly/ecs/component.hpp`). The generated registration touches every component, tag and machine of the schema in that order so each resolves by stable id before its first use, but a type used earlier takes an earlier id. Each merged type keeps its `origin` (the plugin's name; empty for the game's types), and the schema lists its plugins in order.

- **Stable ids.** Every declaration's id is the 64-bit FNV-1a of its qualified name. A qualified name whose id is 0, or that shares its id with another, is refused, naming both.
- **Reserved names.** A plugin named `game`, `app` or `oly`, or listed twice, is refused.
- **Runtime handles.** An action or a machine of a plugin is a handle that resolves its qualified name when the program starts, so a plugin's header, generated once, works in any game whatever the install order. Every `Engine` declares the actions and machines of the schema it was set up with.
- **One definition per C++ type (ODR).** The `cpp-plugin` emitter writes the plugin's own header, `oly/<name>/schema.generated.hpp`, with its types only: no declaration and no registry. The game's header includes each plugin header in install order and defines only the game's own types. The declaration, the registry, the reflection table and the TS output cover the whole merged set.
- Corpus: `engine/schema/format/corpus/merge/`, one folder per case, checked by the `schema.merge` suite. `ok_same_name_in_plugin_and_game` is the case of a game and a plugin declaring the same short name.

## The build flow

```
app.oly, plugins' .oly ─┐ (--app, --plugin / --engine-plugin in install order, --uses)
<game>.oly ─────────────┴► oly-schema ─┬─ cpp ──► schema.generated.hpp, schema_declaration.generated.cpp,
                                       │          schema_registry.generated.cpp, schema_reflection.generated.cpp
                                       │            │
                                       │   game_setup.generated.cpp (written by CMake: setUpGame) ──┤
                                       │   the game's C++ systems (OLY_SYSTEM, OLY_HANDLER) ──┤
                                       │   the plugins + core, ecs, input, app (+ capi and web_host on web) ┴──► one executable,
                                       │                                                                  or <game>.mjs + .wasm
                                       └─ ts ───► one <namespace>.generated.ts per namespace (imports @oly/core/generated)
```

- `oly_add_game` (`cmake/OlyGame.cmake`) runs `oly-schema` on the game's `.oly`, `app.oly` and the `.oly` of each plugin it turns on, writes `game_setup.generated.cpp` (which defines `setUpGame`: `declareSchema`, then install the plugins) and puts it all together. On `web` the WASM is compiled **per game**, because the game's schema and C++ systems are part of it.
- The generated C++ carries `static_assert`s on `sizeof`, `alignof` and `offsetof`, and the handles of the actions, machines and states in the namespace of the file. A wrong name in a native system is a compile error. `declareSchema` declares the events, actions and machines in schema order and declares the reflection table.
- **Load check on the web.** The TS client resolves each declaration it imports by stable id (`olyResolveComponent`, `olyResolveEvent`, `olyResolveAction`, `olyResolveMachine`, `olyResolveState`), and `loadRuntime` checks the size and alignment of each type, its fields (name, type, offset and array length, in order), the values of each enum and the kind of each action, against the module's reflection table. A mismatch throws `SchemaMismatchError`, naming the declaration the module lacks or declares differently. A type only the module has is allowed, so a client need not import every plugin.
- **Where `oly-schema` comes from.** A native build has an `oly-schema` target and runs it (under Wine in the Windows cross-build, through `CMAKE_CROSSCOMPILING_EMULATOR`). A WASM build cannot run what it compiles, so it runs the executable named by `OLY_SCHEMA_TOOL`: inside this repository, the one the `schema-tool` preset builds (`./spur schema-tool`, which `./spur ts` runs first); in a game, the prebuilt one of its version or the one local mode built. `oly_schema_tool` makes that choice for `oly_add_game` and `oly_add_plugin`.
- **The TS schema comes from the game's CMake target**, the only place that knows the game's plugins. With `oly_add_game(... TYPESCRIPT <directory>)`, a custom command writes one `<namespace>.generated.ts` for the game, for `app` and for each plugin with a schema, and the custom target `oly_typescript_schemas` depends on every such file. `./spur ts` builds `oly-schema`, configures a `wasm-games*` preset, builds `oly_typescript_schemas`, generates the test-only schemas of `engine/testing/fixture/schemas/`, then runs `tsc`. `*.generated.ts` is never committed and never edited.
- Link on `web`: `-sALLOW_MEMORY_GROWTH=1 -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=node,web`.

See also: [capi.md](capi.md) (how the `OlyEngine` declares the schema on creation), [Plugins](plugins.md#the-schema-of-a-plugin) and [TypeScript packages](ts-packages.md) (`@oly/core/generated`).
