# Schema in TypeScript

[TypeScript client](README.md) · Contract: [Schema](../contract/schema.md) · C++: [Schema in C++](../cpp/schema.md)

The build turns each `.oly` file into a generated TypeScript module. Every API call takes the entries of those modules: `world.get(entity, Health)`, `context.emit(EnemyDied, …)`, `actions.button(shoot)`. The language itself is in [The `.oly` schema language](../../../engine/schema/format/README.md).

## The kinds of entries

A generated module exports one constant per declaration, and its namespace as the default export:

```ts
import game, { Health, shoot } from "../schema/game.generated.js";
import essentials2d, { Position } from "../schema/essentials2d.generated.js";
```

Every entry has `kind`, `name` and `stableId`. `name` is the qualified name (`"game::Health"`, `"essentials2d::Position"`). `stableId` is the [stable id](../../../engine/schema/format/README.md#stable-ids) of that name, a `bigint`. The runtime resolves each entry against the WASM module by its stable id, never by its position.

### `ComponentType`

```ts
interface ComponentType<Name extends string = string, F extends Fields = Fields> {
  readonly kind: "component";
  readonly name: Name;
  readonly stableId: bigint;
  readonly fields: F;
  readonly layout: ComponentLayout;
}
```

A `component` of the schema. `fields` maps each field name to its [`FieldSpec`](#fieldspec). `layout` holds `size`, `alignment`, `hasPadding` and the offset of each field ([What the build generates](#what-the-build-generates)).

### `TagType`

```ts
interface TagType<Name extends string = string> {
  readonly kind: "tag";
  readonly name: Name;
  readonly stableId: bigint;
}
```

A `tag` of the schema: a type with no data. It goes in the type list of `spawn`, in `add`, `remove` and `has`, and in the `with` and `without` of a query.

### `SchemaType`

```ts
type SchemaType = ComponentType | TagType;
```

What `spawn`, `add`, `remove`, `has` and the query filters take.

### `EventType`

```ts
interface EventType<Name extends string = string, F extends Fields = Fields> {
  readonly kind: "event";
  readonly name: Name;
  readonly stableId: bigint;
  readonly fields: F;
  readonly layout: ComponentLayout;
}
```

An `event` of the schema. `emit`, `on` and `addNativeHandler` take it ([Events in TypeScript](events.md)).

### `StructType`

```ts
interface StructType<Name extends string = string, F extends Fields = Fields> {
  readonly kind: "struct";
  readonly name: Name;
  readonly stableId: bigint;
  readonly fields: F;
  readonly layout: ComponentLayout;
}
```

A `struct` of the schema. It appears as the spec of a field; a value of it is an object of its fields.

### `EnumType`

```ts
interface EnumType<Name extends string = string, Values extends string = string> {
  readonly kind: "enum";
  readonly name: Name;
  readonly stableId: bigint;
  readonly storage: "u8" | "u16" | "u32";
  readonly valueNames: readonly string[];
  readonly values: { readonly [K in Values]: number };
}
```

An `enum` of the schema. A field of the enum holds the index of a value: `Recipe.values.motor` is the index of `motor`, and `valueNames[index]` is its name. `storage` is the integer type that holds the index.

### `ResourceType`

```ts
interface ResourceType<Name extends string = string, F extends Fields = Fields> {
  readonly kind: "resource";
  readonly name: Name;
  readonly stableId: bigint;
  readonly fields: F;
  readonly layout: ComponentLayout;
}
```

A `resource` of the schema. The TypeScript client checks its layout at start-up and has no call that reads or writes it: C++ systems read resources.

### `ActionType`

An `action` of the schema: [Input in TypeScript](input.md#actiontype).

### `Machine`

```ts
interface Machine<Name extends string = string> {
  readonly kind: "machine";
  readonly name: Name;
  readonly stableId: bigint;
  readonly stateNames: readonly string[];
}
```

A `machine` of the schema. `stateNames` holds the qualified names of its states, in declaration order.

### `State`

```ts
interface State<Name extends string = string> {
  readonly kind: "state";
  readonly name: Name;
  readonly stableId: bigint;
  readonly machine: Machine;
  readonly index: number;
}
```

One state of a machine. `index` is its position in `machine.stateNames`. `requestState`, `inState`, `onEnter` and `onExit` take it ([States in TypeScript](states.md)).

### `Namespace`

```ts
interface Namespace {
  readonly name: string;
  readonly types: readonly SchemaType[];
  readonly events: readonly EventType[];
  readonly structs: readonly StructType[];
  readonly enums: readonly EnumType[];
  readonly resources: readonly ResourceType[];
  readonly actions: readonly ActionType[];
  readonly machines: readonly Machine[];
  readonly states: readonly State[];
}
```

What one `.oly` file declares, as the default export of its module. `name` is `game`, `app` or the name of a plugin. Each list holds its entries in declaration order; `types` holds the components and the tags. `loadRuntime` and `GameOptions.namespaces` take a list of namespaces.

## Field types

| Field type in `.oly` | Spec in `fields` | A value reads as |
|---|---|---|
| `f32` `f64` | `"f32"` `"f64"` | `number` |
| `i8` `u8` `i16` `u16` `i32` `u32` | the same name, as a string | `number` |
| `i64` `u64` | `"i64"` `"u64"` | `bigint` |
| `entity` | `"entity"` | [`Entity`](world-and-entities.md#entity) |
| an enum | its `EnumType` | the index of the value, a `number` |
| a struct | its `StructType` | an object of its fields |
| `[T; N]` | an `ArraySpec` | a `readonly` array of `N` values |
| `handle<Atlas>` | a `HandleSpec`, `{ kind: "handle", asset: "game::Atlas" }` | nothing: the field is layout only |

### `FieldSpec`

```ts
type FieldSpec = ScalarType | EnumType | StructType | HandleSpec | ArraySpec;
```

The spec of one field. A scalar is a string; any other spec is an object with a `kind`. Code that reads a spec as a scalar checks `typeof spec === "string"` first.

### `ArraySpec`

```ts
interface ArraySpec<E extends ScalarType | EnumType | StructType | HandleSpec = ScalarType | EnumType | StructType | HandleSpec> {
  readonly kind: "array";
  readonly element: E;
  readonly length: number;
}
```

The spec of an array field: `length` elements of `element`.

### `HandleSpec`

```ts
interface HandleSpec {
  readonly kind: "handle";
  readonly asset: string;
}
```

The spec of an asset handle field, naming its asset by its qualified name. A handle is 8 bytes with alignment 4, and its bytes mean something to the C++ asset server only, so TypeScript checks its size and offset at start-up and does nothing else with it: a handle field, or an array of handles, has no key in `ValueOf`, `ValueInput`, `ReadView` or `WriteView`, a read leaves it out, and `spawn`, `add` and `emit` leave it as zero bits, the null handle; `set` of a struct or an array that holds a handle keeps the handle's bytes. A value that names it anyway, even as an empty array, is a `ContractError` (`<operation> e=<entity> type=<name>: field "<field>" is a handle of <asset>, which TypeScript does not write`). An asset has no constant in the module.

### `NumberScalarType` and `BigScalarType`

```ts
type BigScalarType = "i64" | "u64";
type NumberScalarType = Exclude<ScalarType, BigScalarType>;
```

The scalars a value reads as a `bigint`, and those it reads as a `number`.

### `SpecValue` and `ValueOf`

```ts
type SpecValue<S extends FieldSpec> = S extends "i64" | "u64"
  ? bigint
  : S extends ScalarType
    ? number
    : S extends EnumType
      ? number
      : S extends StructType<string, infer F>
        ? ValueOf<F>
        : S extends ArraySpec<infer E>
          ? readonly SpecValue<E>[]
          : never;

type ValueOf<F extends Fields> = { [K in ValueKeys<F>]: SpecValue<F[K]> };
```

What a read returns: `get`, `SingleRow.get`. One value per field but a handle field: `ValueKeys<F>` is every key of `F` whose spec is not a `HandleSpec` or an array of them.

### `SpecInput` and `ValueInput`

```ts
type SpecInput<S extends FieldSpec> = S extends "i64" | "u64"
  ? bigint
  : S extends ScalarType
    ? number
    : S extends EnumType
      ? number
      : S extends StructType<string, infer F>
        ? ValueInput<F>
        : S extends ArraySpec<infer E>
          ? readonly SpecInput<E>[]
          : never;

type ValueInput<F extends Fields> = { [K in ValueKeys<F>]?: SpecInput<F[K]> };
```

What a write takes: `spawn`, `add`, `set` and `emit`. A value is partial at every level, and an array value may be shorter than the field.

- `spawn`, `add` and `emit` write the value into zeroed memory: a field the value leaves out is zero bits, and an `entity` field is index 0, generation 0.
- `set` writes into the component in place: a top-level field the value leaves out keeps its value.
- In both, a struct or an array that the value names is written whole: what the value leaves out of it is zero bits, except a handle inside it, which keeps its bytes.
- A field name the type does not have is a `ContractError` (`<operation> e=<entity> type=<name>: unknown field "<field>"`). An array value longer than the field is a `ContractError` (`<operation> e=<entity> type=<name>: field "<field>" holds <length> elements and the value has <count>`). An enum value that is not an index of the enum is a `ContractError` (`… field "<field>" holds an index of <enum> in [0, <count>) and the value is <value>`). The whole value is checked before any byte is written.

## What the build generates

`oly_add_game(... TYPESCRIPT <directory>)` writes one module per namespace that declares something: `game.generated.ts`, `app.generated.ts`, and `<plugin>.generated.ts` for each plugin with a schema that the game turns on ([CMake](../cmake.md)). A namespace that declares nothing has no module. The files are generated on every build; they are not committed and not edited.

A module holds the structs and enums in declaration order, then the components and tags, the resources, the events, the actions, and each machine followed by its states:

```ts
export const Health = componentType("game::Health", 0x4865173c81f94251n, { value: "i32" }, { size: 4, alignment: 4, hasPadding: false, offsets: { value: 0 } });
export const shoot = actionType("game::shoot", 0x87e2896e31434cd2n, "button");

export default namespaceOf("game", [Health, shoot]);
```

The layout of a component, event, struct or resource has `size`, `alignment` and `hasPadding`. `hasPadding` is `true` when the fields do not fill `size`, or when a struct the type holds has padding; the padding bytes are not data. It is the same fact as `olyReflectionHasPadding` in the [C API](../c-api.md).

An action, a machine or a state whose name is a reserved word of TypeScript, or the name of a constructor the module imports (`componentType`, `namespaceOf`, …), stops `oly-schema` with `<file>:<line>:<column>: <action|machine|state> "<name>" cannot be a TypeScript constant: it is a reserved word or a name the generated module imports`.

## The check at start-up

### `loadRuntime`

```ts
function loadRuntime(factory: OlyModuleFactory, namespaces: readonly Namespace[]): Promise<Runtime>;
```

Loads the WASM module with `factory`, resolves every entry of `namespaces` by its stable id, and checks each one against the module's reflection table: the size and alignment of each component, event, struct, enum and resource, its padding, its fields in order (a handle field by its kind, offset and array length only), the values of each enum, the kind of each action, and the states of each machine. The module may declare namespaces, and entries, that `namespaces` does not name.

It rejects with `SchemaMismatchError` when an entry is missing or differs. The message names every entry that differs:

```
the WASM module differs from the TS namespaces: type=game::Ghost: the module declares no such type; type=essentials2d::Position: size 8 and alignment 4 in WASM, size 12 and alignment 4 in TS; recompile the WASM or regenerate the TS
```

It throws `ContractError` when the module does not link the web host: `the WASM module does not export olyWebHostInstallScriptInvoker: link the game with oly::web_host`.

```ts
import { loadRuntime, SchemaMismatchError } from "@oly/core";

try {
  const runtime = await loadRuntime(factory, [essentials2d, game]);
} catch (error) {
  if (error instanceof SchemaMismatchError) {
    console.error("rebuild the WASM:", error.message);
  }

  throw error;
}
```

An entry of a namespace not passed to `loadRuntime` is refused by every call that takes it, with a `ContractError`: `type=<name>: type does not belong to this runtime` (`event=`, `action=` and `machine=` for the other kinds).

### `OlyModuleFactory`

```ts
type OlyModuleFactory = () => Promise<OlyModule>;
```

A function that loads the Emscripten module of the game. In the browser, [`moduleFactoryFromUrl`](web-host.md#modulefactoryfromurl) returns one. In Node, a test imports the `.mjs` and calls its default export.

### `Runtime`

```ts
class Runtime {
  readonly namespaces: readonly Namespace[];
  createEngine(config?: EngineConfig): Engine;
  createWorld(): World;
}
```

One loaded WASM module and the namespaces it was checked against. `createEngine` creates an `Engine` with its own `World` ([Engine, loop and systems](engine-and-systems.md#runtimecreateengine)). `createWorld` creates a `World` with no `Engine` ([World and entities](world-and-entities.md#runtimecreateworld)). One runtime serves any number of engines and worlds.
