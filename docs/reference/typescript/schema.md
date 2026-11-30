# Schema in TypeScript

[TypeScript client](README.md) · Concept: [Schema](../../explanation/concepts/schema.md) · C++: [Schema in C++](../cpp/schema.md)

The `.oly` file is explained in the [concept page](../../explanation/concepts/schema.md); its field types and naming rules are in [The `.oly` schema language](../../../engine/schema/format/README.md). This page shows what TS gets from them.

## The five kinds of entries

TS gets every entry from the generated module of its namespace, `game.generated.js` for the game's and `<plugin>.generated.js` for a plugin's:

```ts
import game, { Health, shoot } from "../schema/game.generated.js";
```

The default export is the `Namespace` you pass to `loadRuntime`. You pass the entries to every API call: `world.get(entity, Health)`, `context.emit(EnemyDied, ...)`, `actions.button(shoot)`. There are no string lookups at run time.

### The namespace object

The default export is a `Namespace`. The runtime keeps the ones you pass as `runtime.namespaces`.

| Member | What it holds |
|---|---|
| `name` | the namespace's name: `game`, or the plugin's |
| `types` | the components and tags of the namespace, in declaration order |
| `events` | the events, in declaration order |
| `actions` | the input actions, in declaration order |
| `states` | the states, in declaration order |

Each entry has `name`, its qualified name (`game::Health`), and `stableId`, a `bigint` that is the [stable id](../../../engine/schema/format/README.md#stable-ids) of that name. The runtime does not use positions: it asks the WASM module for the id of each entry by its stable id when `loadRuntime` runs.

## Field types

| Type | TS reads it as |
|---|---|
| `f32` `f64` | `number` |
| `i8` `u8` `i16` `u16` `i32` `u32` | `number` |
| `entity` | `Entity` |

The schema has no 64-bit integers because they would need `BigInt`.

### `ValueOf`

```ts
type ValueOf<F extends Fields> = { [K in keyof F]: number };
```

The type of the values of a component's fields: one `number` per field name. `Partial<ValueOf<C["fields"]>>` is what `spawn`, `add` and `emit` accept for a component or an event `C` ([`SpawnValues`](world-and-entities.md#spawnvalues)).

## What the build generates

Each namespace that declares something has its own module, `<namespace>.generated.ts`, in the directory that `TYPESCRIPT` names ([`oly_add_game`](../cmake.md)). A module has one constant per entry and the namespace as the default export:

```ts
export const Health = componentType("game::Health", 0x4865173c81f94251n, { value: "i32" }, { size: 4, alignment: 4, offsets: { value: 0 } });
// ...
export default namespaceOf("game", [Position, Health, Weapon, Target, Enemy, Frozen, EnemyDied, move, aim, shoot, menu, playing]);
```

A namespace that declares nothing has no module. Import `@oly/core/generated` only in `*.generated.ts`. The files are generated, never committed and never edited.

## The check at start-up

```ts
import { loadRuntime, SchemaMismatchError } from "@oly/core";

try {
  const runtime = await loadRuntime(factory, [game]);
} catch (error) {
  if (error instanceof SchemaMismatchError) {
    console.error("rebuild the WASM:", error.message);
  }

  throw error;
}
```

`loadRuntime` resolves each entry of the namespaces you pass by its stable id, and checks the size and alignment of each type and event and the kind of each action. The message names every entry that differs: `type=game::Ghost: the module declares no such type`, or `type=game::Position: size 8 and alignment 4 in WASM, size 16 and alignment 8 in TS`. The module may declare namespaces that you do not pass: a client imports only what it uses.

An entry from a namespace that you did not pass to `loadRuntime` is refused by the API calls with a `ContractError` (`type=<qualified name>: type does not belong to this runtime`).
