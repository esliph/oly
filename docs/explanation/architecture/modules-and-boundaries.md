# Modules and boundaries

[Docs](../../README.md#explanation) · [Oly architecture](README.md)

Code in `cmake/OlyModule.cmake`, `cmake/OlyPlugin.cmake`, `tools/check_boundaries.py` and the `CMakeLists.txt` of each module. The rules the lint applies, one by one: [Boundary rules](../../reference/contributor/boundary-rules.md). This page says what the modules are, how they depend on each other, and why the boundaries are enforced by the build and a lint instead of by hiding types.

## Dependency graph

```mermaid
graph BT
  ecs --> core
  input --> core
  assets --> ecs
  assets --> core
  app --> ecs
  app --> input
  app --> assets
  capi --> app
  webHost_native["web_host (C++, web only)"] --> capi
  nativeHost["native_host (C++, native only, SDL3)"] --> app
  plugins["plugins (oly_add_engine_plugin, oly_add_plugin)"] --> app
  games["games (oly_add_game)"] --> capi
  games --> webHost_native
  games --> nativeHost
  games --> plugins
  schema["schema (C++, built for the machine)"] --> core
  schema_typescript["schema_typescript (C++, built for the machine)"] --> schema
  webHost["@oly/web-host"] --> tscore["@oly/core"]
  testing["@oly/testing"] --> tscore
```

| Module | CMake target | `DEPENDS` | Type |
|---|---|---|---|
| `core` | `oly::core` | none | `STATIC` |
| `ecs` | `oly::ecs` | `core` | `STATIC` |
| `input` | `oly::input` | `core` | `STATIC` |
| `assets` | `oly::assets` | `ecs core` | `STATIC`; a web build leaves `FileSource` out and loads with no thread |
| `app` | `oly::app` | `input ecs assets core` | `STATIC` |
| `capi` | `oly::capi` | `app input ecs core` | `OBJECT` |
| `web_host` | `oly::web_host` | `capi` | `OBJECT`, built only with Emscripten |
| `native_host` | `oly::native_host` | `app input ecs core`, and SDL3 | `STATIC`, built only with `OLY_BUILD_NATIVE_HOST` |
| `schema` | `oly::schema` | `core` | `STATIC`, not built with Emscripten |
| `schema_typescript` | `oly::schema_typescript` | `schema` | `OBJECT`, not built with Emscripten |

`schema` and `schema_typescript` make `oly-schema`, which runs at build time, so they are built for the machine that builds; a WASM build runs the `oly-schema` of the `schema-tool` preset ([schema-and-codegen.md](schema-and-codegen.md)).

`capi`, `web_host` and `schema_typescript` are `OBJECT`. A static library would drop what nothing references: the `EMSCRIPTEN_KEEPALIVE` exports of `capi` and `web_host`, and the namespace-scope initializer with which the TypeScript emitter registers itself in `oly-schema`.

`assets` sits under `app`, not inside it: the asset server keeps its loaded assets in `World` resources (`Assets<T>`), so it needs `ecs`, and nothing in it needs the `Engine`. `app` owns the server and runs its apply point once per fixed step ([Assets](../assets.md)).

`native_host` depends on `app`, never on `capi`: a C++ game and a C++ host use `oly::app::Engine` directly. It links SDL3 statically and `PUBLIC`, so a game's drawing code can include `<SDL3/SDL.h>`.

## Plugins in the graph

A plugin is a `STATIC` target (an `INTERFACE` target for a public plugin with no source file) that links the modules of its `DEPENDS` and the plugins of its `PLUGINS` ([plugins.md](plugins.md)). A game links the plugins it turns on and their dependencies. Nothing in `engine/` depends on a plugin under `plugins/`; the engine's test plugins live in `engine/testing/fixture/plugins/` and are engine code.

| Plugin | CMake target | `DEPENDS` | `PLUGINS` |
|---|---|---|---|
| `essentials2d` | `oly::essentials2d` | `ecs app core` | none |
| `essentials3d` | `oly::essentials3d` | `ecs app core` | none |
| `physics2d` | `oly::physics2d` | `ecs app` | `essentials2d` |
| `math` | `oly::math` | `core ecs app` | — |
| `crowd2d` | `oly::crowd2d` | `core ecs app` | `math` |
| `canvas2d` | `oly::canvas2d` | `core ecs assets app native_host` | `math render2d`; built only with `OLY_BUILD_NATIVE_HOST` |
| `text2d` | `oly::text2d` | `core ecs assets app native_host` | `essentials2d math render2d canvas2d`; built only with `OLY_BUILD_NATIVE_HOST` |
| `camera2d` | `oly::camera2d` | `core ecs app input` | `essentials2d math shapes2d` |
| `inspector` | `oly::inspector` | `core ecs assets app` | none; not built with Emscripten |
| `inspector_imgui` | `oly::inspector_imgui` | `core ecs assets app input native_host` | `inspector`; built only with `OLY_BUILD_NATIVE_HOST` |
| `recorder` | `oly::recorder` | `core ecs app native_host` | none; built only with `OLY_BUILD_NATIVE_HOST` |
| `counting` (test) | `oly::counting` | `ecs app` | none |
| `doubling` (test) | `oly::doubling` | `ecs assets app` | `counting` |
| `kinematics` (test) | `oly::kinematics` | `ecs app` | none |
| `lights`, `bells` (test) | `oly::lights`, `oly::bells` | `ecs app input` | none |
| `thruster` (test, public) | `thruster` | `ecs` | none |

## How the boundaries are enforced

The boundaries do not hold by convention. Three mechanisms enforce them:

1. **The build.** `oly_add_module(NAME <m> DEPENDS <...>)` links only the declared modules, and `oly_add_engine_plugin` and `oly_add_plugin` do the same with `DEPENDS` and `PLUGINS`. `ecs` does not link `capi`, so an include of `capi` inside the ECS does not compile.
2. **The boundary lint**, `oly.lint.boundaries` (`tools/check_boundaries.py`, a `ctest` test, with its own test in `oly.lint.boundaries_selftest`). CMake writes a manifest of the modules, plugins and games with their `DEPENDS` (`oly_boundaries.json`), and the lint checks every include and import against it. Dependencies are `PUBLIC` and transitive, so the build accepts an include of a dependency of a dependency; only the lint catches an include that is not declared. It also keeps Emscripten inside the web environment, Dear ImGui inside plugins, and each environment out of the core and out of the other environment.
3. **The TS surface test** (`ts.core.unit`, `surface.test.ts`). It checks the public exports of `@oly/core` against the versioned list `engine/environments/web/clients/typescript/core/api/public-exports.txt`, so adding to the public API is an explicit change of that file.

Why `detail/` and a lint, and not pimpl: the hot-path templates (`Query<Ts...>::each`, `World::get<T>`, `World::spawn<Ts...>`) must see `Table` and `Archetype` to inline. Hiding them behind pimpl or a virtual interface would put an indirection in the iteration loop. The compiler sees the details; the lint rejects a use of them from outside the module.

## Plugin boundaries

Three rules make a plugin publishable on its own, and they hold from the first plugin, so moving one out of this repository later costs nothing:

- a plugin includes only public headers of the modules and plugins it declares, never a `detail/` of another;
- a plugin is its own CMake target, with no path relative to the repository root;
- a plugin's `.oly` reaches `oly-schema` as an argument, never through a fixed path.

The lint checks plugins like modules and adds rules of its own: nothing in `engine/` includes a plugin of `plugins/`, `oly_add_engine_plugin` is only for `plugins/` and `engine/`, `oly_add_engine_test_game` is only for `engine/`, and no game name appears in `plugins/`, in a path or in a file.

## Vocabulary

- Game concepts never enter `engine/`, and game names appear only in `engine/testing/fixture/`.
- The same verb holds across the three surfaces (C++, C API, TS): `spawn`, `destroy`, `add`, `remove`, `has`, `get`, `query`, `eachBlock` ([Glossary](../../reference/glossary.md)).
- The `oly` prefix appears only in the C API (`oly*`, `OlyWorld`, `OLY_API`) and in what is internal to `capi`. The `extern "C"` symbols share one global namespace in the WASM module with libc and the game's exports, and the prefix avoids collisions. The C++ (`oly::ecs::World`) and TS (`World`) APIs do not repeat it.
- The `ById` suffix marks the variant that takes a `ComponentId` at run time: `addById`, `removeById`, `hasById`, `getById`, `tryGetById`, `queryById`.
