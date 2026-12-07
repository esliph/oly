# World and entities in TypeScript

[TypeScript client](README.md) · Contract: [Changes and validity](../contract/changes.md) · C++: [World and entities in C++](../cpp/world-and-entities.md)

When a change applies, what a handle names and what stays valid are in the [contract](../contract/changes.md). The examples use `Position` from `essentials2d.generated.js` and `Player`, `Enemy`, `Health` and `Frozen` from `game.generated.js`.

## Where the World comes from

| Situation | The `World` | Who disposes it |
|---|---|---|
| a game with a loop | `engine.world`, from `runtime.createEngine()` | `engine.dispose()` |
| a tool, a test or a benchmark with no loop | `runtime.createWorld()` | `world.dispose()` |
| a system, handler, task or hook | the methods of its context | — |

### `Runtime.createWorld`

```ts
createWorld(): World;
```

Creates an empty `World` that no `Engine` owns. The caller disposes it.

### `Engine.world`

```ts
readonly world: World;
```

The `World` of the engine. `engine.dispose()` disposes it. During `frame`, its `spawn`, `destroy`, `add` and `remove` throw `ContractError` (`<operation> e=<entity> type=<name>: direct structural change during frame; use context.spawn/destroy/add/remove`); `get`, `set`, `has`, `isAlive` and `query` stay allowed.

### `World.dispose`

```ts
dispose(): void;
```

Frees the `World`. A second call does nothing. It throws `ContractError` for the world of an engine (`dispose: World belongs to the Engine; use engine.dispose()`) and inside `eachBlock` (`dispose: World in iteration (eachBlock); dispose after the loop`). Any call after `dispose` throws `ContractError` (`<operation>: World already disposed`).

### `World.handle`

```ts
readonly handle: number;
```

The address of the `OlyWorld` that the client passes to the [C API](../c-api.md). A game does not need it.

## Create entities

### `World.spawn`

```ts
spawn<const Ts extends readonly SchemaType[]>(types: Ts, values?: SpawnValues<Ts>): Entity;
```

Creates an entity with the components and tags of `types` and returns it, alive. A component with no value in `values` starts as zero bits. It throws `ContractError` for a type repeated in `types` (`spawn type=<name>: type repeated in types`), for a value whose component is not in `types` (`spawn type=<name>: value for a component that is not in types`), for an unknown field, during `frame` and inside `eachBlock` (`spawn: structural change during eachBlock`).

```ts
const player = world.spawn([Player, Position, Health], {
  "essentials2d::Position": { x: 100, y: 50 },
  "game::Health": { value: 3 },
});

const marker = world.spawn([]);
```

### `SpawnValues`

```ts
type SpawnValues<Ts extends readonly SchemaType[]> = {
  [C in Extract<Ts[number], ComponentType> as C["name"]]?: ValueInput<C["fields"]>;
};
```

The second argument of `spawn`: one optional key per component of the list, named by the component's qualified name, whose value is a [`ValueInput`](schema.md#specinput-and-valueinput). A tag has no key.

### `SystemContext.spawn`

```ts
spawn<const Ts extends readonly SchemaType[]>(types: Ts, values?: SpawnValues<Ts>): Entity;
```

The same arguments and argument checks as `World.spawn`, deferred, and allowed inside `eachBlock`: the entity is alive at the end of the phase, and the returned handle can already be used in the deferred calls of the same system (`add`, `remove`, `destroy`, `scopeTo`).

### `HandlerContext.spawn`, `TaskContext.spawn`, `StateContext.spawn`

```ts
spawn<const Ts extends readonly SchemaType[]>(types: Ts, values?: SpawnValues<Ts>): Entity;
```

The same arguments and checks as `World.spawn`, direct: the entity is alive when the call returns. It is unscoped until [`scopeTo`](states.md#scope-automatic-clean-up) names a machine.

## Read and write values

### `get`

```ts
get<F extends Fields>(entity: Entity, type: ComponentType<string, F>): ValueOf<F>;
```

On `World` and on every context. Returns a copy of the component: changing the copy does not change the world. It throws `ContractError` for a dead entity (`get e=<entity> type=<name>: dead entity`) and for an entity without the component (`get e=<entity> type=<name>: entity does not have the component`).

### `set`

```ts
set<F extends Fields>(entity: Entity, type: ComponentType<string, F>, value: ValueInput<F>): void;
```

On `World` and on every context. Writes the fields that `value` names, at once, in every context: it is not a structural change. A top-level field that `value` leaves out keeps its value ([`ValueInput`](schema.md#specinput-and-valueinput)). It throws `ContractError` like `get`, and for a value that does not fit.

```ts
world.set(player, Position, { x: 0 });
```

### `has`

```ts
has(entity: Entity, type: SchemaType): boolean;
```

On `World` and on every context. `true` when the live entity has the component or tag.

## Add and remove components

### `World.add`

```ts
add<F extends Fields>(entity: Entity, type: ComponentType<string, F>, value?: ValueInput<F>): void;
add(entity: Entity, type: SchemaType): void;
```

Adds the component with `value`, or the tag. A component the entity already has gets `value` in place of its old value. It throws `ContractError` for a dead entity, for an unknown field, during `frame` and inside `eachBlock`.

### `World.remove`

```ts
remove(entity: Entity, type: SchemaType): void;
```

Removes the component or tag. Removing a type the entity does not have does nothing. It throws `ContractError` for a dead entity, during `frame` and inside `eachBlock`.

### `SystemContext.add`, `SystemContext.remove`

```ts
add<F extends Fields>(entity: Entity, type: ComponentType<string, F>, value?: ValueInput<F>): void;
add(entity: Entity, type: SchemaType): void;
remove(entity: Entity, type: SchemaType): void;
```

Deferred to the end of the phase; [Changes and validity](../contract/changes.md) says how deferred changes combine. An unknown field throws `ContractError` at the call.

### `add` and `remove` of the other contexts

`HandlerContext`, `TaskContext` and `StateContext` have `add` and `remove` with the signatures of `World.add` and `World.remove`, direct, with the same errors.

## Destroy and check

### `destroy`

```ts
destroy(entity: Entity): void;
```

On `World`, direct; on `HandlerContext`, `TaskContext` and `StateContext`, direct; on `SystemContext`, deferred to the end of the phase. The direct forms throw `ContractError` for a dead entity (`destroy e=<entity>: dead entity`), and `World.destroy` also during `frame` and inside `eachBlock`.

### `isAlive`

```ts
isAlive(entity: Entity): boolean;
```

On `World` and on every context. `false` for a destroyed entity, for an entity whose slot holds a newer generation, and for `NullEntity`.

## Entity handles

### `Entity`

```ts
type Entity = number;
```

An entity handle: `generation * 2^32 + index`. It is a plain `number`: it goes in `entity` fields, in a `Map` or a `Set`, and compares with `===`. A generation above 2 097 151 does not fit in a JavaScript number: reading such an entity throws `ContractError` (`packEntity e=<index>:<generation>: generation above 2097151 does not fit in a JS number`).

### `NullEntity`

```ts
const NullEntity: Entity;
```

The handle that names no entity: index `0xffffffff`, generation 0. `isAlive(NullEntity)` is `false`.

### `formatEntity`, `entityIndex`, `entityGeneration`

```ts
function formatEntity(entity: Entity): string;
function entityIndex(entity: Entity): number;
function entityGeneration(entity: Entity): number;
```

`formatEntity` returns `"<index>:<generation>"`, the form error messages use. `entityIndex` and `entityGeneration` return the two parts.

## Debugging the world

### `World.checkInvariants`

```ts
checkInvariants(): string | null;
```

Checks the internal consistency of the `World`. Returns `null` when it is consistent, or a message that names the first broken invariant. A test calls it after each step: [Debug the world](../../how-to/debug-the-world.md).
