# TypeScript packages

npm workspaces at the root, a single `package-lock.json`, `tsconfig.base.json` (`strict`, ES2022, `NodeNext`) and project references. Each package compiles to its own `dist/` (tests in `dist-tests/`). The workspace pins TypeScript 5.6.3 and `@types/node` 20.17.6. Tests with `node:test`.

What each package exports is in [TypeScript client](../../reference/typescript/README.md#packages).

## `@oly/core`

The engine on the TS side (`engine/environments/web/clients/typescript/core/`), with no DOM and no node (`types: []`): it runs in node, in the browser and in a worker. What depends on the environment comes in by injection (the WASM module factory, the time, the input).

`loadRuntime(factory, namespaces)` returns the `Runtime`, which creates the `Engine` (`createEngine(config)`) and the `World` (`createWorld()`). The runtime resolves each declaration of `namespaces` by its stable id when it loads. The namespaces come from the game's generated `<namespace>.generated.ts` modules, built with the `@oly/core/generated` constructors. `@oly/core/internal` (`Bridge`, `bridgeOf`, `moduleOf`, `componentIdOf`, `Heap`, `scalarSize`) is only for `engine/`.

The exact public list is `engine/environments/web/clients/typescript/core/api/public-exports.txt` ([how the boundaries are enforced](modules-and-boundaries.md#how-the-boundaries-are-enforced)).

Implementation rules:

- **Only the `Bridge` calls WASM exports.** Every call that may allocate goes through it, and it does `sync()`: if memory grew, the old `ArrayBuffer` was detached and the heap views are recreated.
- **Copy-free views.** `Block.read/write` and `EventBatch.read` return fields that read the heap through the column address and the struct stride. They are only valid inside the callback.
- **TS validates before calling C++.** Invalid usage throws `ContractError` with operation, entity and type. With asserts disabled in Release, reaching the `OLY_ASSERT` would be undefined behaviour.
- **`Entity` is a `number`**: `generation × 2³² + index`, with generation up to `0x1FFFFF` to fit in 53 bits.
- **`World` locked during `frame`.** A direct structural change in a TS system is a `ContractError`; the system uses `context.spawn/destroy/add/remove`.
- One-off reads (`get`, `single`) cross the boundary a constant number of times per call and return copies.

## `@oly/web-host`

Thin browser layer (`engine/environments/web/host/js/`). It implements with DOM APIs the ports that `core` receives by injection and has no engine rule, except the start order that `runGame` fixes:

- `Game` and `runGame(game)`: a game derives `Game` and starts with one call. `runGame` finds the canvas, loads the runtime, creates the engine, calls `onStart`, attaches the input and starts the loop, and undoes the steps already done when one fails. It is the only function here that holds a rule of its own: the order of those steps. It calls the three functions below.
- `moduleFactoryFromUrl(url)`: loads a game's Emscripten `.mjs`.
- `runInBrowser(engine)`: loop via `requestAnimationFrame` and `visibilitychange` → `setHidden`.
- `attachBrowserInput(engine, canvas)`: keyboard and `blur` on `window`, `pointerdown` on the canvas, `pointerup`/`pointermove` on `window`, position converted to canvas pixels. `preventDefault` only for buttons bound to some action.

Loop and input are kept separate because they change for different reasons.

## `@oly/testing`

`@oly/testing` (`engine/testing/`, private) holds the `fixture` game (`engine/testing/fixture/`, the only place in the engine with game names), the integration tests against the real WASM (`tests/wasm/`) and the boundary, loop and event benchmarks (`bench/`). It stays outside `@oly/core` so as not to create a cycle in the project references or put game names in the package.
