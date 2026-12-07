# TypeScript packages

[Docs](../../README.md#explanation) · [Oly architecture](README.md)

Code in `engine/environments/web/clients/typescript/core/` (`@oly/core`), `engine/environments/web/host/js/` (`@oly/web-host`) and `engine/testing/` (`@oly/testing`). What each package exports: [TypeScript client](../../reference/typescript/README.md). Why a TS game keeps its per-entity work in C++: [Web boundary](../web-boundary.md).

The packages are npm workspaces at the root, with one `package-lock.json`, `tsconfig.base.json` (`strict`, ES2022, `NodeNext`) and project references. Each package compiles to its own `dist/`, and its tests to `dist-tests/`. The workspace pins TypeScript 5.6.3 and `@types/node` 20.17.6. Tests use `node:test`.

## `@oly/core`

The engine on the TS side, with no DOM and no node (`types: []`): it runs in node, in the browser and in a worker. What depends on the environment comes in by injection: the WASM module factory, the time and the input.

`loadRuntime(factory, namespaces)` loads the module, resolves each declaration of `namespaces` by its stable id and checks it against the module's reflection table ([schema-and-codegen.md](schema-and-codegen.md)). It returns the `Runtime`, which creates the `Engine` (`createEngine(config)`) and the `World` (`createWorld()`). The namespaces are the game's generated `<namespace>.generated.ts` modules, built with the constructors of `@oly/core/generated`.

The package has three entry points. `.` is the public API, whose exact list is `core/api/public-exports.txt`, checked by a test ([Modules and boundaries](modules-and-boundaries.md#how-the-boundaries-are-enforced)). `./generated` is for generated code only, and `./internal` (`Bridge`, `bridgeOf`, `moduleOf`, `componentIdOf`, `Heap` and the other helpers of the sibling packages) only for `engine/`; the boundary lint refuses any other import of them.

How it is built, and why:

- **Only the `Bridge` calls WASM exports.** Every call that may allocate goes through it, and it calls `sync()` after: if memory grew, the old `ArrayBuffer` is detached, and the heap views are recreated.
- **Copy-free views.** `Block.read` and `write` and `EventBatch.read` return fields that read the heap through the column address and the struct stride, so a block costs no copy. They are valid only inside the callback. A `u64` or `i64` field reads as a `bigint`, which allocates.
- **TS validates before calling C++.** Invalid use throws `ContractError` with the operation, the entity and the type. In a release build the `OLY_ASSERT` behind it is compiled out, so reaching it would be undefined behaviour.
- **`Entity` is a `number`**: `generation × 2³² + index`, with the generation up to `0x1FFFFF` so the value fits in the 53 bits of a double.
- **The `World` is locked during `frame`.** A direct structural change in a TS system throws `ContractError`; the system uses `context.spawn`, `destroy`, `add` and `remove`, which are deferred.
- One-off reads (`get`, `single`) cross the boundary a constant number of times per call and return copies.

## `@oly/web-host`

A thin browser layer. It implements with DOM APIs the ports that `@oly/core` receives by injection, and holds no engine rule:

- `moduleFactoryFromUrl(url)` loads a game's Emscripten `.mjs`.
- `runInBrowser(engine)` drives `frame` with `requestAnimationFrame`, and turns `visibilitychange` into `setHidden`.
- `attachBrowserInput(engine, canvas)` listens to the keyboard, `blur` and the pointer's moves and releases on `window`, and to `pointerdown` and `contextmenu` on the canvas, converting positions to canvas pixels. It calls `preventDefault` only for a key or button bound to an action, so the page keeps every other key.
- `Game` and `runGame(game)`: a game derives `Game` and starts with one call. `runGame` finds the canvas, loads the runtime, creates the engine, calls `onStart`, attaches the input and starts the loop, and undoes the steps already done when one fails. That order is the only rule the package holds.

The loop and the input are separate functions because they change for different reasons.

## `@oly/testing`

`@oly/testing` (`engine/testing/`, private) holds the `fixture` game (`engine/testing/fixture/`, the only place in the engine with game names), the integration tests against the real WASM (`tests/wasm/`, run as `ts.testing.wasm`) and the boundary, loop and event benchmarks (`bench/`). It stays outside `@oly/core` so the project references have no cycle and the published package has no game names.
