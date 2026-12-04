# Events in C++

[Reference](../../README.md#reference) · Contract: [Events](../contract/events.md) · TypeScript: [Events in TypeScript](../typescript/events.md)

Headers: `oly/app/engine.hpp`, `oly/app/handler.hpp`, `oly/app/context.hpp` and `oly/app/system_parameters.hpp`. When events are dispatched, in what order, and what a handler may find: [Events](../contract/events.md).

## Declare, emit, handle

An event is a trivially copyable struct. The schema declares it (`event EnemyDied { entity: entity, x: f32, y: f32 }`) and the build generates `game::EnemyDied` ([Schema in C++](schema.md)).

### `Engine::declareEvent`

```cpp
template <class T>
EventTypeId declareEvent(std::string_view name = oly::core::typeName<T>());
```

Declares the event type `T` and returns its `EventTypeId`. The declaration order is the dispatch order of the types ([Handler order](../contract/events.md#handler-order)). `setUpGame` declares the events of the schema, so a game does not call it. `T` must be trivially copyable, with an alignment no larger than `__STDCPP_DEFAULT_NEW_ALIGNMENT__`; otherwise it does not compile. Stops with `OLY_ASSERT` inside `frame` (`declareEvent: event "<name>" declared during frame`) and for a type declared twice (`declareEvent: event "<name>" already declared`).

### `Events::emit` and `EngineContext::emit`

```cpp
template <class E>
void Events<E>::emit(const E& event);
template <class T>
void EngineContext::emit(const T& event);
```

Emits `event` from a system (the [`Events<E>`](engine-and-systems.md#events) parameter), a handler, a task or a hook. From the code that owns the `Engine`: [`Engine::emit`](engine-and-systems.md#engineemit). When it is dispatched: [When events are dispatched](../contract/events.md#when-events-are-dispatched). A type that is not declared stops with `OLY_ASSERT` (`emit: event "<T>" not declared`); in a system, the first `frame` reports it (`system "<name>" emits event "<T>", which is not declared`).

```cpp
void killDead(oly::app::Query<const game::Health, const oly::essentials2d::Position, oly::ecs::With<game::Enemy>> enemies, oly::app::Events<game::EnemyDied> enemyDied) {
  enemies.each([&](oly::ecs::Entity entity, const game::Health& health, const oly::essentials2d::Position& position) {
    if (health.value <= 0) {
      enemyDied.emit(game::EnemyDied{entity, position.x, position.y});
    }
  });
}

OLY_SYSTEM(killDead);
```

### `OLY_HANDLER`

```cpp
OLY_HANDLER(name, EventType)
```

Defines `void name(oly::app::HandlerContext& context, std::span<const EventType> events)` and registers it by name, so a client finds it ([C++ systems, handlers and hooks](engine-and-systems.md#c-systems-handlers-and-hooks)). The body follows the macro.

```cpp
OLY_HANDLER(countKill, game::EnemyDied) {
  game::Score& score = std::get<1>(context.query<game::Score>().single());

  score.kills += static_cast<int32_t>(events.size());
}
```

### `Engine::on`

```cpp
using HandlerFunction = void (*)(HandlerContext& context);

template <class T>
HandlerId on(std::string_view name, HandlerFunction function, void* userData = nullptr);
```

Registers `function` as a handler of the event type `T` and returns its `HandlerId`. A `HandlerFunction` takes the context alone, so the registration of an `OLY_HANDLER` is a captureless lambda that passes the batch in. `userData` comes back from `context.userData()`. Handlers of one type run in registration order, once per round, with the whole batch ([Handler order](../contract/events.md#handler-order)). Stops with `OLY_ASSERT` inside `frame` (`on: handler "<name>" registered during frame`) and for a type that is not declared (`on: handler "<name>" for event "<T>" not declared`). A chain of rounds longer than `maxEventRounds` stops with `dispatchEvents: limit of <n> event rounds exceeded; pending: <events>` ([Rounds](../contract/events.md#rounds)).

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&killDead>(oly::app::Update{}, "killDead");
engine.on<game::EnemyDied>("countKill", [](oly::app::HandlerContext& context) { countKill(context, context.events<game::EnemyDied>()); });
```

**On the web**, the client registers it by name: [TypeScript](../typescript/events.md).

## Handlers receive batches

A handler receives every event of its type in the round as one `std::span<const EventType>`, in emission order. The span points into the event queue and is valid only during the call. The engine removes no duplicate, and an entity an event names may already be destroyed ([Events](../contract/events.md)).

```cpp
OLY_HANDLER(collectCoin, game::CoinCollected) {
  game::Score& score = std::get<1>(context.query<game::Score>().single());

  for (const game::CoinCollected& collected : events) {
    if (context.isAlive(collected.coin)) {
      context.destroy(collected.coin);
      score.coins += 1;
    }
  }
}
```

## The handler context

A handler receives a `HandlerContext`: the calls of [`EngineContext` and `DirectContext`](engine-and-systems.md#the-contexts), and the members below. It is valid only during the call.

### `HandlerContext::events`

```cpp
template <class T>
std::span<const T> events() const;
uint32_t eventCount() const noexcept;
const void* eventData() const noexcept;
```

`events<T>()` is the batch of the handler's type; another `T` stops with `OLY_ASSERT` (`events: type "<T>" is not the event type of handler "<name>"`). The batch does not change while the handlers of its type run. `eventCount()` is its length and `eventData()` its first event, for code that does not know `T` at compile time; the layout is the one of the event struct.

### `HandlerContext::eventType`

```cpp
EventTypeId eventType() const noexcept;
HandlerId handlerId() const noexcept;
std::string_view name() const noexcept;
void* userData() const noexcept;
```

The `EventTypeId` of the batch, the `HandlerId` that `on` returned for the running handler, the name it was registered with and the `userData` given to `on`: for a function registered several times, to know which registration runs.

## Restrict handlers to states

A restricted handler runs only while its states are active ([Systems and handlers restricted to states](../contract/states.md#systems-and-handlers-restricted-to-states)).

### `Engine::setHandlerStates`

```cpp
void setHandlerStates(HandlerId handler, std::initializer_list<State> states);
```

Restricts the handler to the given states; an empty list removes every restriction. Stops with `OLY_ASSERT` inside `frame` (`setHandlerStates: state restriction during frame`), for a `HandlerId` that `on` did not return (`setHandlerStates: handler=<id> out of range (<n> handlers)`), for a machine the `Engine` did not declare (`setHandlerStates: machine "<name>" is not declared in this Engine`) and for a state its machine does not declare (`setHandlerStates: state=<index> out of range for machine "<name>" (<n> states)`).

```cpp
OLY_HANDLER(endRound, game::PlayerDied) {
  context.requestState(game::gameOver);
}
```

**Where you own the `Engine`** (native):

```cpp
const oly::app::HandlerId endRoundId = engine.on<game::PlayerDied>("endRound", [](oly::app::HandlerContext& context) { endRound(context, context.events<game::PlayerDied>()); });

engine.setHandlerStates(endRoundId, {game::playing});
```

**On the web**, the client restricts it by name: [TypeScript](../typescript/events.md).

### `Engine::setHandlerStateMask`

```cpp
void setHandlerStateMask(HandlerId handler, Machine machine, StateMask mask);
```

The restriction for one machine as a mask, as [`Engine::setSystemStateMask`](engine-and-systems.md#enginesetsystemstatemask): it replaces that machine's restriction, and 0 removes it. A bit of a state the machine does not declare stops with `OLY_ASSERT` (`setHandlerStates: mask 0x<mask> with a state that machine "<name>" does not declare (<n> states)`).
