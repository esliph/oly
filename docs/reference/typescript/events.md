# Events in TypeScript

[TypeScript client](README.md) · Contract: [Events](../contract/events.md) · C++: [Events in C++](../cpp/events.md)

When events are dispatched, in what order handlers run, what a round is and why the entity named in an event may be dead are in the [contract](../contract/events.md). The examples use `Position` from `essentials2d` and these entries of `game.oly`:

```
tag Corpse
event EnemyDied { enemy: entity, x: f32, y: f32 }
event PlayerDied {}
machine round { playing, gameOver }
```

## Declare, emit, handle

An event is declared in the schema ([Schema in TypeScript](schema.md#eventtype)). The engine takes the events of the WASM module when it is created.

### `emit`

```ts
emit<F extends Fields>(type: EventType<string, F>, value?: ValueInput<F>): void;
```

On every context. Queues one event of `type`. A field that `value` leaves out is zero bits. It throws `ContractError` for an unknown field (`emit type=<name>: unknown field "<field>"`), for a value that does not fit, and for an event of another runtime (`event=<name>: event does not belong to this runtime`).

```ts
context.emit(EnemyDied, { enemy: block.entity(row), x: position.x.get(row), y: position.y.get(row) });
```

### `Engine.on`

```ts
on<F extends Fields>(type: EventType<string, F>, name: string, handler: HandlerFunction<F>): HandlerRegistration;
```

Registers a TypeScript handler of `type`. It throws `ContractError` during a frame (`on handler=<name>: registration during frame`) and after an interrupted frame.

```ts
engine.on(EnemyDied, "countKill", (_context, batch) => {
  score.kills += batch.count;
});
```

### `HandlerFunction`

```ts
type HandlerFunction<F extends Fields = Fields> = (context: HandlerContext, batch: EventBatch<F>) => void;
```

### `Engine.addNativeHandler`

```ts
addNativeHandler(type: EventType, name: string): HandlerRegistration;
```

Registers the C++ handler declared with `OLY_HANDLER(name, Event)`. It throws `ContractError` when no C++ handler has that name (`addNativeHandler name=<name>: no native handler with that name (declare it with OLY_HANDLER)`), when the C++ handler is for another event (`addNativeHandler name=<name> event=<event>: the native handler is for another event type`), and with the messages of `on` for the other errors.

### `HandlerRegistration`

```ts
interface HandlerRegistration {
  readonly id: number;
  inState(...states: State[]): HandlerRegistration;
}
```

What `on` and `addNativeHandler` return. `id` is the id of the handler in the engine.

## Handlers receive batches

### `EventBatch`

```ts
class EventBatch<F extends Fields = Fields> {
  readonly type: EventType;
  readonly count: number;
  read(): ReadView<F>;
}
```

The events of one type that a handler receives in one round, in emission order. `count` is the number of events. `type` names the event, for a function that serves several handlers. `read()` returns one view per field, with the same members as a [query view](queries.md#readfield-and-writefield), indexed by event: `batch.read().x.get(index)`.

The views read the event queue in the WASM memory, with no copy. They are valid only during the handler call. `read` after the call throws `ContractError` (`read type=<name>: EventBatch used outside the handler call`).

```ts
engine.on(EnemyDied, "spawnCorpses", (context, batch) => {
  const events = batch.read();

  for (let index = 0; index < batch.count; ++index) {
    context.spawn([Corpse, Position], { "essentials2d::Position": { x: events.x.get(index), y: events.y.get(index) } });
  }
});
```

## The handler context

### `HandlerContext`

```ts
class HandlerContext {
  readonly eventType: EventType;
  readonly name: string;
  // and the members every context has
}
```

`eventType` and `name` are those of the registration. Its `spawn`, `destroy`, `add`, `remove` and `scopeTo` are direct ([The contexts](engine-and-systems.md#the-contexts)). The entity an event names may be dead: check it with `isAlive` before a direct change.

```ts
engine.on(EnemyDied, "destroyEnemy", (context, batch) => {
  const enemies = batch.read().enemy;

  for (let index = 0; index < batch.count; ++index) {
    const enemy = enemies.get(index);

    if (context.isAlive(enemy)) {
      context.destroy(enemy);
    }
  }
});
```

## Restrict handlers to states

### `HandlerRegistration.inState`

```ts
inState(...states: State[]): HandlerRegistration;
```

Makes the handler run only in the given states, checked every round ([States](../contract/states.md)). A call replaces the restriction of the previous one; an empty list removes it. It throws `ContractError` during a frame (`inState handler=<name>: state restriction during frame`), after an interrupted frame, and for a state of another runtime.

```ts
engine.on(PlayerDied, "endRound", (context) => context.requestState(gameOver)).inState(playing);
```
