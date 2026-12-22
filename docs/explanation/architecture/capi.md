# `capi`: the C API

[Docs](../../README.md#explanation) · [Oly architecture](README.md)

`capi` (`engine/runtime/capi/`) exposes the `extern "C"` C API (`c_api.cpp`, `engine_api.cpp`) for clients in other languages. It knows no environment: on `web`, the web host (`engine/environments/web/host/native/`) installs the invoker that calls JavaScript. Every function, type and constant is in the [C API reference](../../reference/c-api.md); this page explains the design.

C++ never goes through this API. A C++ game and a C++ host use `oly::app::Engine` directly, which is why `native_host` depends on `app` and not on `capi`.

## Design points

- **The headers are valid C.** `oly/capi/c_api.h` and `oly/capi/engine_api.h` compile as C11 and as C++20, so a C, C#, Rust or Lua client consumes the real ABI. `capi.foreign_client` is a `.c` program that includes only them and drives an engine.
- **`OlyWorld` is opaque.** It holds the `World` and a stack of iteration slots. The game's C++ systems reach the `World` through `oly::capi::worldOf(OlyWorld*)`.
- **`olyQueryBegin` returns an `OlyIteration*`** with its own descriptor buffer (`count`, the address of the entities, the address of each column). A nested iteration does not overwrite the outer one. `olyQueryEnd` must close the top slot.
- **`OlyEngine`** holds an `OlyWorld` and the `Engine` on top of it: one `World` per `OlyEngine`, declared before the `Engine`, so it outlives the `Engine` and its plugins, and two engines never share a machine's scope tag. `olyEngineCreate` takes the step rate, the step cap, the event round cap, the thread count and the number of fixed steps an archetype stays empty before the `World` removes it, then calls `oly::app::setUpGame` ([app.md](app.md#plugins-and-setupgame)), which declares the schema's events, actions and machines in schema order and installs the game's plugins. The `capi` test executables are not games, so they define `setUpGame` by hand.
- **Identity at the boundary is the stable id.** A client resolves each declaration it imports once (`olyResolveComponent`, `olyResolveEvent`, `olyResolveAction`, `olyResolveMachine`, `olyResolveState`), then calls with the dense handles. A 64-bit id crosses as two `uint32_t` halves.
- **Native names are resolved at creation.** `OLY_SYSTEM`, `OLY_HANDLER(name, EventType)` and `OLY_STATE_HOOK` register C++ functions by name. A native system registered through the C API carries the access its signature declares. An unknown name returns `OLY_INVALID_HANDLER`; a wrong event type, `OLY_HANDLER_TYPE_MISMATCH`.
- **Script systems are exclusive.** A script system has no C++ signature, so its descriptor declares access to everything: it conflicts with every system of its phase and runs alone, on the calling thread. `olyEngineOrderSystems` orders two systems by id, and `olyEngineOrderSystemByName` orders one against a name, the only handle a client has on the system of a plugin. Phases are the built-in ones, by number; a phase a plugin declares is not reachable here.
- **Current context.** `olyDirectSpawn` and `olyContextScopeTo` act in the context the client is in: direct in a handler, task or hook; deferred in a system.
- A script call with no invoker installed is a contract violation (`OLY_ASSERT`, with kind and id).

## The script invoker

`olyEngineSetScriptInvoker(engine, invoker, userData)` installs, per engine, the one function that runs all script code of that engine; `userData` lets a client pass its own handle. On `web`, `olyWebHostInstallScriptInvoker(engine)` installs an invoker that calls `Module.olyInvokeScript`; the TS `Bridge` calls it right after `olyEngineCreate`. There is no `addFunction` and no growing function table. `kind` says what to call and what the other arguments mean:

| `kind` | `id` | `events` / `eventCount` |
|---|---|---|
| `OLY_SCRIPT_SYSTEM` | system | null / 0; one call per system per step |
| `OLY_SCRIPT_HANDLER` | handler | the batch, with the event struct's layout / batch size; one call per batch |
| `OLY_SCRIPT_TASK` | `scriptId` | null / 1 on the last run of an `after`, otherwise 0 |
| `OLY_SCRIPT_TASK_DISCARD` | `scriptId` | null / 0 |
| `OLY_SCRIPT_STATE_HOOK` | `hookId` | null / the state on the other side of the change (the source in an `onEnter`, the destination in an `onExit`) |

One function per engine, dispatched by `kind` in each client, keeps the core free of any environment: the core calls a function pointer, and only the web host knows it ends in JavaScript.

## See also

- [TypeScript packages](ts-packages.md): the TS side that consumes this API
- [Schema, `oly-schema` and each game's WASM module](schema-and-codegen.md): the link contract with the game's generated code
- [Web boundary](../web-boundary.md): why the boundary is crossed per block, per batch or per system
