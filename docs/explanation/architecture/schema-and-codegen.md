# Schema, oly-schema and each game's WASM module

## The `.oly` schema

The game declares everything in a `<game>.oly` file, the single source of the data layout for every environment and language (together with the `.oly` of its plugins):

```
# game.oly
component Health { value: i32 }
tag Enemy
event EnemyDied { entity: entity, x: f32, y: f32 }
action move: axis2d
machine game { menu, playing }
```

- Scalar types: `f32 f64 i8 u8 i16 u16 i32 u32 i64 u64 entity`. The other declarations are `struct`, `enum` and `resource`, and a field may be a fixed array `[T; N]` or name a struct or an enum of its own namespace or of one it sees. C++ emits `uint64_t`, `enum class`, plain structs and `std::array`.
- Fields in declaration order, natural alignment. A component becomes a trivial struct; the column stores structs (SoA across components, AoS inside the component).
- The grammar, the naming rules, the limits and the test corpus are in `engine/schema/format/README.md`.
- A plugin may bring its own `.oly`, with components, tags and events only. `oly-schema` merges it with the game's ([Plugin schemas](#plugin-schemas)).

## `oly-schema`

`oly-schema` (`engine/schema/codegen/`) is a C++ executable:

```
usage: oly-schema [<game.oly>] [--app <file.oly>] [--plugin <name>=<file.oly> ...] [--engine-plugin <name>=<file.oly> ...] [--uses <name>=<name>[,<name>...] ...] --emit <emitter>=<target> [--emit <emitter>=<target> ...]
```

For example, `oly-schema game.oly --plugin counting=counting.oly --emit cpp=<dir> --emit ts=<file>`. The `--plugin` and `--emit` arguments may come in any order; the order of the `--plugin` arguments is the install order. `--uses <name>=<other>[,<other>...]` lists, for a plugin given before, every plugin whose namespaces its file may name (CMake passes the transitive closure); a plugin without `--uses` sees none, and a `--uses` that names a plugin no `--plugin` gives, or a used plugin not given before it, is an error naming both. A malformed `--plugin` or `--uses` prints the usage.

- It parses, validates, lays out and hashes the schema once. Every client gets the same layout and the same hash, because no client computes them.
- An emitter turns the schema into the code of one language. The C++ emitter is part of the core (C++ is the engine language, not a client). A client's emitter lives in its environment folder and registers itself into `oly-schema` when linked; the TS emitter is `engine/environments/web/clients/typescript/codegen/`. Adding a language is one folder and one `add_subdirectory`; the generator core does not change.
- Errors report `<file>:<line>:<column>: <message>` and the build fails without writing any file. `oly-schema` reads every input file before writing anything.

## Plugin schemas

Each plugin with a schema reaches `oly-schema` as a `--plugin <name>=<file.oly>` argument; CMake passes them in install order ([plugins.md](plugins.md#schema-merge)).

- **The engine's own schema** is `engine/runtime/app/app.oly`, namespace `app`. `--app <file.oly>` merges it first, and every file may name it. CMake passes it on every run for a game or a plugin (`oly_app_schema`); the `app` module generates `oly/app/schema.generated.hpp` from it with the `cpp-plugin` emitter, and every other header includes that one, so `app::Clock` is defined once.
- `mergeSchemas` parses each file with its own validation, then merges them: `app`'s declarations, the plugins' declarations in install order, then the game's. That order gives the `ComponentId` order and the event dispatch order. Each merged type keeps its `origin` (the plugin's name; empty for the game's types), and the schema lists its `plugins` in order.
- Names are flat. A name repeated across files is an error at the later one: `<file>:<line>:<column>: repeated name "X"; first declared at <file>:<line>:<column>`.
- A plugin file declares components, tags, events and actions; a state there is an error. An action is a handle resolved by its qualified name at run time, so a plugin's header, generated once, does not depend on any game's install order. A state id is still a `constexpr` position in the game's header.
- Each file is one namespace, so a client resolves each declaration by the stable id of its qualified name and does not depend on the plugin set. With no `--plugin`, the output has only the game's namespace.
- **The `cpp-plugin` emitter** writes `<dir>/schema.generated.hpp` with the plugin's own types: no declaration and no registry. `oly_add_plugin` passes `<generated>/oly/<name>`, so the header is `oly/<name>/schema.generated.hpp`.
- The game's `cpp` output includes each plugin header in install order and defines only the game's own types, so no type is defined twice (ODR). The declaration, the registry and the `ts` output cover the whole merged set.
- Corpus: `engine/schema/format/corpus/merge/`, one folder per case, checked by the `schema.merge` suite.

## The build flow

```
plugins' .oly ─┐ (--plugin, in install order)
<game>.oly ────┴► oly-schema ─┬─ cpp ──► schema.generated.hpp + schema_registry.generated.cpp
                              │            │
                              │   game_setup.generated.cpp (written by CMake: setUpGame) ──┤
                              │   the game's C++ systems (OLY_SYSTEM, OLY_HANDLER) ──┤
                              │   the plugins + oly::capi + app + input + ecs + core + oly::web_host ┴──► emcc ──► <game>_game.mjs + .wasm
                              └─ ts ───► web/schema/<namespace>.generated.ts (imports @oly/core/generated)
```

- `oly_add_game` (`cmake/OlyGame.cmake`) runs `oly-schema` on the game's `.oly` and the `.oly` of each plugin it turns on (`PLUGINS`), writes `game_setup.generated.cpp` (which defines `setUpGame`: declare the schema, then install the plugins) and puts it all together. The WASM is compiled **per game**.
- The generated C++ has `static_assert`s on `sizeof`, `alignof` and `offsetof` ("diverges from oly-schema"), and the handles of the actions, machines and states, in the namespace of the file. A wrong name in a native system is a compile error.
- **Stable id**: the 64-bit FNV-1a of a declaration's qualified name. The C API resolves it (`olyResolveComponent`, `olyResolveEvent`, `olyResolveAction`, `olyResolveState`), and `loadRuntime` checks the size and alignment of each type, the fields of each (name, type, offset and array length, in order), the values of each enum and the kind of each action that the client imports, throwing `SchemaMismatchError` that names the declaration the module lacks or declares differently.
- **Where `oly-schema` is built**: native presets build it with the tree. A WASM build cannot run a tool it compiles to WASM, so the `wasm` image builds it for the machine with the `schema-tool` preset (`./spur schema-tool`, which `./spur ts` runs first). There, `oly_add_game` and `oly_add_plugin` run the executable named by the cache variable `OLY_SCHEMA_TOOL` (default `build/schema-tool/bin/oly-schema`); `oly_schema_tool` makes that choice for both.
- **The TS schema comes from the game's CMake target**, the only place that knows the game's plugins. With `oly_add_game(... TYPESCRIPT <directory>)`, a custom command writes the merged schema as TS to that directory, one `<namespace>.generated.ts` for the game, for `app` and for each plugin with a schema (`web/schema/` in a game made by `oly new`), and the custom target `oly_typescript_schemas` depends on every such file. `./spur ts` builds `oly-schema`, configures a `wasm-games*` preset (default `wasm-games`), builds `oly_typescript_schemas`, generates the test-only schemas of `engine/testing/fixture/schemas/` with `oly-schema` directly, each into a directory named after its `.oly` (the pair in `schemas/nested/` also gives a plugin file, to test a struct of a namespace the client does not import), then runs `tsc`. `*.generated.ts` is never committed and never edited.
- Link: `-sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=node,web`, growable memory. The output goes to `build/<preset>/games/<game>_game.{mjs,wasm}`.

See also: [capi.md](capi.md) (how the `OlyEngine` declares the schema on creation) and [TypeScript packages](ts-packages.md) (the TS side: `@oly/core/generated`).
