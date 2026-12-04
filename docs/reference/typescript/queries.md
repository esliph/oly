# Queries in TypeScript

[TypeScript client](README.md) · Contract: [Changes and validity](../contract/changes.md) · C++: [Queries in C++](../cpp/queries.md)

What a query visits and the rules while it iterates are in the [contract](../contract/changes.md). This page adds the rules that exist only in TypeScript: the views and the `raw()` arrays read the WASM memory, and the memory can move.

The examples use `Position` from `essentials2d` and these entries of `game.oly`:

```
struct Stack { item: u16, count: u16 }

component Velocity { x: f32, y: f32 }
component Health { value: i32 }
component Inventory { slots: [Stack; 8] }
tag Player
tag Enemy
```

## The query spec

### `QuerySpec`

```ts
interface QuerySpec {
  read?: readonly ComponentType[];
  write?: readonly ComponentType[];
  with?: readonly SchemaType[];
  without?: readonly SchemaType[];
}
```

| Key | The query visits entities that | The block gives |
|---|---|---|
| `read` | have the component | a read view |
| `write` | have the component | a read and write view |
| `with` | have the component or tag | nothing |
| `without` | do not have the component or tag | nothing |

Every key is optional: `{ with: [Enemy] }` visits every enemy and reads no data.

### `World.query`

```ts
query(spec: QuerySpec): Query;
```

On `World` and on every context. Returns the query of `spec`. The same `read` and `write` lists, in the same order, with the same filters, return the same `Query` object. It throws `ContractError` for a tag in `read` or `write` (`query type=<name>: a tag cannot go in read or write; use with/without`) and for a type repeated across `read` and `write` (`query type=<name>: type repeated in read/write`).

## Iterate

### `Query.eachBlock`

```ts
eachBlock(callback: (block: Block) => void): void;
```

Calls `callback` once per table that matches, with all its rows. During the callback, `spawn`, `destroy`, `add` and `remove` on the `World` throw `ContractError` (`<operation> e=<entity> type=<name>: structural change during eachBlock`); the deferred calls of a `SystemContext` are allowed.

```ts
context.query({ read: [Velocity], write: [Position] }).eachBlock((block) => {
  const velocity = block.read(Velocity);
  const position = block.write(Position);

  for (let row = 0; row < block.count; ++row) {
    position.x.set(row, position.x.get(row) + velocity.x.get(row) * context.fixedDeltaTime);
    position.y.set(row, position.y.get(row) + velocity.y.get(row) * context.fixedDeltaTime);
  }
});
```

### `Block`

```ts
class Block {
  readonly count: number;
  entity(row: number): Entity;
  read<F extends Fields>(type: ComponentType<string, F>): ReadView<F>;
  write<F extends Fields>(type: ComponentType<string, F>): WriteView<F>;
}
```

One table of the query: `count` rows. `entity(row)` is the entity of a row. `read` returns a view of a component of `read` or `write`; `write` returns a view of a component of `write`. Each view has one member per field of the component.

| Call | `ContractError` |
|---|---|
| `read` or `write` of a type outside the query | `<read\|write> type=<name>: type is not in the query` |
| `write` of a type in `read` | `write type=<name>: type is not in the query's write (only in read or outside it)` |
| any method after the callback returned | `<operation>: block used outside the eachBlock callback` |

The views are not checked after the callback: a view used outside it reads whatever the memory holds.

### `ReadField` and `WriteField`

```ts
interface ReadField {
  get(row: number): number;
  raw(): RawField;
}

interface WriteField extends ReadField {
  set(row: number, value: number): void;
}
```

The view of a field that reads as a `number`: a scalar other than `i64` and `u64`, an `entity`, or an enum. `get` and `set` read and write the WASM memory directly, with no copy; they follow the growth of the memory. The `set` of an enum field throws `ContractError` for a value that is not an index of the enum (`set field=<field> type=<enum>: <value> is not an index in [0, <count>)`).

A struct field is a nested view of its fields, and an array field is an [`ArrayView`](#arrayview).

### `BigReadField` and `BigWriteField`

```ts
interface BigReadField {
  get(row: number): bigint;
  raw(): RawBigField;
}

interface BigWriteField extends BigReadField {
  set(row: number, value: bigint): void;
}
```

The view of an `i64` or `u64` field. Each `get` allocates a `bigint`.

### `ArrayView`

```ts
interface ArrayView<V> {
  readonly length: number;
  at(index: number): V;
}
```

The view of an array field: `length` element views, each a field view or a struct view. `at` throws `ContractError` for an index outside the array (`at field=<field> index=<index>: out of range, the array holds <length> elements`).

```ts
const slots = block.read(Inventory).slots;

for (let index = 0; index < slots.length; ++index) {
  total += slots.at(index).count.get(row);
}
```

### `raw()`

```ts
raw(): RawField;    // { array, base, stride }
raw(): RawBigField; // on BigReadField and BigWriteField
```

Returns the typed array under the field: the element of `row` is `array[base + row * stride]`. A loop over `raw()` makes no method call per element ([Keep the hot path fast](../../how-to/keep-the-hot-path-fast.md)).

- The array is the WASM memory. A call that allocates in the WASM can grow the memory and replace it: any spawn, add, emit, or engine call. After such a call, the array is stale; call `raw()` again.
- For an `entity` field the array is a `Uint32Array`: `array[base + row * stride]` is the index and the next element is the generation.
- For an `i64` or `u64` field the array is a `BigInt64Array` or a `BigUint64Array`.

```ts
world.query({ read: [Velocity], write: [Position] }).eachBlock((block) => {
  const positionX = block.write(Position).x.raw();
  const velocityX = block.read(Velocity).x.raw();

  for (let row = 0; row < block.count; ++row) {
    positionX.array[positionX.base + row * positionX.stride] += velocityX.array[velocityX.base + row * velocityX.stride];
  }
});
```

### `RawBigField`

```ts
interface RawBigField {
  readonly array: BigInt64Array | BigUint64Array;
  readonly base: number;
  readonly stride: number;
}
```

What `raw()` returns for an `i64` or `u64` field.

## Exactly one: `single` and `trySingle`

### `Query.single`

```ts
single(): SingleRow;
```

Returns the only row across every table of the query. It throws `ContractError` when the query has no row or more than one (`single: query with <count> rows; expected 1`).

### `Query.trySingle`

```ts
trySingle(): SingleRow | null;
```

Returns the only row, or `null` when the query has none. It throws `ContractError` for more than one row (`trySingle: query with <count> rows; expected 0 or 1`).

### `SingleRow`

```ts
class SingleRow {
  readonly entity: Entity;
  get<F extends Fields>(type: ComponentType<string, F>): ValueOf<F>;
}
```

The row that `single` or `trySingle` returned: its entity, and a copy of each component of `read` and `write` taken at the call. Changing the copy does not change the world: write with `set(row.entity, …)`. `get` of a type outside `read` and `write` throws `ContractError` (`get type=<name>: type is not in the query`).

```ts
const player = context.query({ read: [Health], with: [Player] }).trySingle();

if (player === null) {
  return;
}

context.set(player.entity, Health, { value: player.get(Health).value - 1 });
```
