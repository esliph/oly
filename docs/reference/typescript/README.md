# TypeScript client

[Reference](../../README.md#reference)

The TypeScript client is the TypeScript API over the [C API](../c-api.md), in the `web` environment. It runs wherever the web host runs: a browser tab or Node. It has no DOM code: drawing and sound belong to the game.

The behaviour every language shares (the order of a frame, deferred changes, event rounds, scope) is in [the contract](../contract/loop.md). The pages here give the TypeScript names, signatures and messages, and the rules that exist only in TypeScript.

## Packages

| Package | What it holds |
|---|---|
| `@oly/core` | the client: `loadRuntime`, `Engine`, `World`, queries, contexts, events, input, schedule, states |
| `@oly/core/generated` | the constructors that generated modules call; only `*.generated.ts` imports it |
| `@oly/web-host` | the web host: `Game`, `runGame`, `runInBrowser`, `attachBrowserInput`, `moduleFactoryFromUrl` |

The exports of `@oly/core` are listed in `engine/environments/web/clients/typescript/core/api/public-exports.txt`; those of `@oly/web-host` in `engine/environments/web/host/js/src/index.ts`. How the packages are built: [TypeScript packages](../../explanation/architecture/ts-packages.md).

## Pages

| Page | What it covers |
|---|---|
| [Schema](schema.md) | the generated modules, entry types, field types, `loadRuntime` and its check |
| [World and entities](world-and-entities.md) | `World`, spawn, read, write, add, remove, destroy, `Entity` |
| [Queries](queries.md) | `query`, `eachBlock`, field views, `raw()`, `single` |
| [Engine, loop and systems](engine-and-systems.md) | `Engine`, `frame`, systems, phases, contexts, pause, save and restore |
| [Events](events.md) | `emit`, handlers, `EventBatch` |
| [Input](input.md) | actions, bindings, host input |
| [Schedule](schedule.md) | `after`, `every`, tasks |
| [States](states.md) | machines, hooks, scope |
| [The web host](web-host.md) | `@oly/web-host` |

## Errors

The client throws two classes of its own. Their messages are listed in [Errors](../errors.md).

### `ContractError`

```ts
class ContractError extends Error {
  constructor(message: string);
}
```

Thrown when a call breaks a rule of the API: a dead entity, a missing component, a context used after its call, a block used outside its callback, a type from another runtime. `name` is `"ContractError"`. The message starts with the operation, then the entity (`e=<index>:<generation>`) and the type when the call has them. A value that does not fit is refused before any byte is written.

A contract error that the C++ core detects (`OLY_ASSERT`) is not a `ContractError`: it stops the WASM module.

### `SchemaMismatchError`

```ts
class SchemaMismatchError extends Error {
  constructor(message: string);
}
```

`loadRuntime` rejects with it when the WASM module lacks a declaration that the generated modules name, or declares it with another layout or kind ([The check at start-up](schema.md#the-check-at-start-up)). `name` is `"SchemaMismatchError"`.

## C++ in a web game

A web game can run part of its gameplay in C++. TypeScript registers the C++ systems, handlers and hooks by name: [C++ systems, handlers and hooks](engine-and-systems.md#c-systems-handlers-and-hooks). The plugins a game turns on install their C++ systems when the engine is created ([Plugins](../plugins/README.md)).
