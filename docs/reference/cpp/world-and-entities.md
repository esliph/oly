# World and entities in C++

[Reference](../../README.md#reference) · Concept: [World and entities](../../explanation/concepts/world-and-entities.md) · TypeScript: [World and entities in TypeScript](../typescript/world-and-entities.md)

Headers: `oly/ecs/world.hpp`, `oly/ecs/entity.hpp`, `oly/ecs/command_buffer.hpp`, `oly/ecs/observer.hpp`, `oly/ecs/diagnostics.hpp`, `oly/app/context.hpp` for the contexts of handlers, tasks and hooks, and `oly/app/system_parameters.hpp` for the `Commands` of a system. Which calls are direct and which are deferred: [Direct and deferred changes](../../explanation/concepts/world-and-entities.md#direct-and-deferred-changes).

## Where the World comes from

### `World`

```cpp
oly::ecs::World world;
```

A `World` is not copyable. Declare it before the `Engine` that uses it, so it outlives the `Engine`. In the game's `main`, a test or a tool, you create it. Inside a system, handler, task or hook you use the context methods instead. Who owns it: [Where the World comes from](../../explanation/concepts/world-and-entities.md#where-the-world-comes-from).

A tool or a benchmark can use the ECS alone, with no `Engine`:

```cpp
#include "oly/ecs/world.hpp"

struct Position { float x, y; };
struct Velocity { float x, y; };
struct Frozen {};  // tag: component with no data

oly::ecs::World world;
oly::ecs::Entity player = world.spawn(Position{0, 0}, Velocity{1, 2});

// Iterates only entities with Position and Velocity and without the Frozen tag.
world.query<Position, const Velocity>(oly::ecs::Without<Frozen>{})
    .each([](Position& position, const Velocity& velocity) {
      position.x += velocity.x;
      position.y += velocity.y;
    });

// Structural changes during iteration go through the CommandBuffer.
oly::ecs::CommandBuffer commands = world.commands();
world.query<const Position>().each([&](oly::ecs::Entity entity, const Position& position) {
  if (position.x > 100) {
    commands.destroy(entity);
  }
});
world.flush(commands);
```

### `Engine::world`

```cpp
explicit Engine(ecs::World& world, EngineConfig config = {});
ecs::World& world() noexcept;
```

The `Engine` keeps a reference to the `World` you pass, and `world()` returns it.

```cpp
oly::ecs::World world;
oly::app::Engine engine(world);
```

## Create entities

### `World::spawn`

```cpp
Entity spawn();
template <class... Ts>
Entity spawn(Ts&&... components);
```

`spawn()` creates an entity with no components. `spawn(components...)` creates it directly in its final archetype, with no intermediate moves. Lvalues are copied. A component you do not list is not on the entity; one you list with `{}` starts with every field at `0`. Tags go in the list as empty structs. Stops with `OLY_ASSERT` (`spawn during iteration=<n>`) while a query iterates, and a repeated type is a compile error.

```cpp
oly::ecs::Entity player = engine.world().spawn(Player{}, Position{100.0f, 50.0f}, Velocity{0.0f, 0.0f}, Health{3});
```

### `DirectContext::spawn`

```cpp
ecs::Entity spawn();
template <class... Ts>
ecs::Entity spawn(Ts&&... components);
```

The `spawn` of `HandlerContext`, `TaskContext` and `StateContext`. It calls `World::spawn`; the entity is born unscoped, until `scopeTo` ties it to a machine.

### `Commands::spawn`

```cpp
ecs::Entity spawn();
template <class... Ts>
ecs::Entity spawn(Ts&&... components);
```

Records the `spawn` and one `add` per component in the phase's `CommandBuffer`. The handle is valid at once; the entity is alive when the phase ends. The entity is born unscoped, until `scopeTo` ties it to a machine.

```cpp
void spawnWave(oly::app::Commands commands) {
  oly::ecs::Entity rock = commands.spawn(Position{});
  oly::ecs::Entity marker = commands.spawn();
  oly::ecs::Entity enemy = commands.spawn(Enemy{}, Position{100.0f, 50.0f}, Health{3});
}

OLY_SYSTEM(spawnWave);
```

### `CommandBuffer::spawn`

```cpp
Entity spawn();
```

Reserves an index immediately and returns the handle. The entity becomes alive on `World::flush`.

### `CommandBuffer::append`

```cpp
void append(CommandBuffer& source);
```

Moves every command of `source` after this buffer's, in recording order, together with the entities `source` reserved, and leaves `source` empty. Both buffers must come from the same `World` (`OLY_ASSERT`: `append: the buffers belong to different Worlds`).

## Read and write values

### `get`

```cpp
template <class T>
T& World::get(Entity entity);
template <class T>
T& EngineContext::get(ecs::Entity entity);
```

Returns a reference to the stored component. Write through it. `get<T>` marks the component as changed at `changeTick()`; `get<const T>` does not, so read through the `const` form. It is a contract violation if the entity is dead or lacks `T`: `OLY_ASSERT` with the message `get e=<index>:<generation> type=<T>`. `T` cannot be a tag. The reference is invalid after any structural change ([What stays valid](../../explanation/concepts/world-and-entities.md#what-stays-valid)).

```cpp
void hurtPlayer(oly::app::Query<Health, oly::ecs::With<Player>> players) {
  auto [player, health] = players.single();
  health.value -= 1;
}

OLY_SYSTEM(hurtPlayer);
```

### `tryGet`

```cpp
template <class T>
T* World::tryGet(Entity entity) noexcept;
template <class T>
T* EngineContext::tryGet(ecs::Entity entity) noexcept;
```

Returns a pointer, or `nullptr` if the entity is dead or lacks `T`. `T` cannot be a tag. `tryGet<T>` marks the component as changed; `tryGet<const T>` does not.

```cpp
if (Shield* shield = shields.tryGet(player)) {   // shields: Lookup<Shield>; context.tryGet<Shield> in a handler
  shield->charge = 0.0f;
}
```

### `changeTick`, `advanceChangeTick`, `changeTickOf`

```cpp
Tick World::changeTick() const noexcept;
Tick World::advanceChangeTick(uint32_t count);
template <class T>
Tick World::changeTickOf(Entity entity) const;
```

Every row keeps one 64-bit [change tick](../glossary.md) per data component: the `World`'s change tick when the row entered the table (spawn, a move between tables, `restore`) or when a mutable access last wrote it. A new `World` starts at 1. `advanceChangeTick(count)` (`count > 0`) reserves `count` new ticks, returns the first and leaves `changeTick()` at the last; the `Engine` calls it between the segments of a phase. `changeTickOf<T>` reads the tick of one component: `OLY_ASSERT` with `changeTickOf e=<index>:<generation> type=<T>` if the entity is dead or lacks `T`.

### `get` and `tryGet` with a tick

```cpp
template <class T>
T& World::get(Entity entity, Tick tick);
template <class T>
T* World::tryGet(Entity entity, Tick tick) noexcept;
```

Like `get` and `tryGet`, marking the component with `tick` instead of `changeTick()`. A `tick` above `changeTick()` stops with `OLY_ASSERT` (`get e=<index>:<generation> type=<T> tick=<tick> above the change tick=<changeTick>`). `Lookup<T>` uses them with its system's tick.

### `has`

```cpp
template <class T>
bool World::has(Entity entity) const noexcept;
template <class T>
bool EngineContext::has(ecs::Entity entity) const noexcept;
```

Checks without reading. It works on tags and returns `false` for a dead entity.

### `getById`, `tryGetById`, `hasById`

```cpp
void* World::getById(Entity entity, ComponentId componentId);
void* World::tryGetById(Entity entity, ComponentId componentId) noexcept;
const void* World::tryGetById(Entity entity, ComponentId componentId) const noexcept;
bool World::hasById(Entity entity, ComponentId componentId) const noexcept;
```

The same three operations by `ComponentId`, for code that does not know the type at compile time. `getById` stops with `OLY_ASSERT` (`getById e=<index>:<generation> type=<name>`) if the entity is dead or the component is absent; a tag is also an error. The non-const `tryGetById` and `getById` mark the component as changed; the `const` overload of `tryGetById` does not.

## Add and remove components

### `World::add`

```cpp
template <class T>
void add(Entity entity, T&& value);
```

Adds `T` with `value`, or assigns it if the entity already has `T`. The entity moves to another archetype. Stops with `OLY_ASSERT` (`add e=<index>:<generation> type=<T>`) if the entity is dead or a query iterates. A tag takes an empty struct.

### `World::remove`

```cpp
template <class T>
void remove(Entity entity);
```

Removes `T`; no effect if the entity does not have it. Stops with `OLY_ASSERT` (`remove e=<index>:<generation> type=<T>`) if the entity is dead or a query iterates. Removing an implied component while its implier stays stops with `remove e=<index>:<generation> type=<T> implied by <Implier>`.

### `DirectContext::add`, `DirectContext::remove`

```cpp
template <class T>
void add(ecs::Entity entity, T&& value);
template <class T>
void remove(ecs::Entity entity);
```

Direct, like the `World` calls they forward to.

### `Commands::add`, `Commands::remove`

```cpp
template <class T>
void add(ecs::Entity entity, T&& value);
template <class T>
void remove(ecs::Entity entity);
```

Deferred to the end of the phase.

```cpp
void freezeEnemy(oly::app::Query<const Health, oly::ecs::With<Enemy>> enemies, oly::app::Commands commands) {
  oly::ecs::Entity enemy = std::get<0>(enemies.single());

  commands.add(enemy, Frozen{});
  commands.add(enemy, Slow{0.5f});
  commands.add(enemy, Slow{0.25f});
  commands.remove<Frozen>(enemy);
}

OLY_SYSTEM(freezeEnemy);
```

`Slow{0.25f}` replaces the value of the previous `Slow`, because the entity already has it.

### `addById`, `removeById`

```cpp
void World::addById(Entity entity, ComponentId componentId, void* value);
void World::removeById(Entity entity, ComponentId componentId);
```

The same operations by `ComponentId`. `addById` moves from `value` (the caller still owns the moved-from object) and ignores it for a tag. `DirectContext`, `Commands` and `CommandBuffer` have the same two methods.

## Destroy and check

### `World::destroy`

```cpp
void destroy(Entity entity);
```

Destroys the entity. Stops with `OLY_ASSERT` (`destroy e=<index>:<generation> during iteration=<n>`) if the entity is dead or a query iterates. `DirectContext::destroy` forwards to it; `Commands::destroy` defers it to the end of the phase, and `CommandBuffer::destroy` to the flush.

```cpp
commands.destroy(enemy);   // commands: Commands in a system; context.destroy in a handler
```

### `World::isAlive`

```cpp
bool isAlive(Entity entity) const noexcept;
bool EngineContext::isAlive(ecs::Entity entity) const noexcept;
bool Commands::isAlive(ecs::Entity entity) const noexcept;
```

`true` while the entity is alive. A handle from an entity that died is `false`, even if its index was reused. After `destroy` through `Commands` the answer stays `true` until the end of the phase.

### `World::isIterating`

```cpp
bool isIterating() const noexcept;
```

`true` while a query iterates or an observer runs. While it is `true`, direct structural changes, registering observers and `flush` stop on `OLY_ASSERT`.

## Image and restore

### `World::image`, `World::restore`

```cpp
WorldImage image() const;
void restore(const WorldImage& image);
void restoreResource(ResourceId id, std::span<const std::byte> bytes);
uint32_t slotCount() const noexcept;
```

`image` describes the storage of the `World` as tables: the generation of every entity slot, the free list in the order the next `spawn` takes it, and the archetypes in creation order, the empty one first, each with its signature, its entities in row order and one block of bytes per data column. It points into the `World` and is valid until its next structural change. An entity reserved by a `CommandBuffer` that was not flushed stops `image` on `OLY_ASSERT`.

`restore` rebuilds a `World` from an image with one copy per column. The `World` must never have held an entity (`slotCount() == 0`) and have only the empty archetype, and every component the image names must be trivially copyable: schema types are. It keeps the entity handles, the generations, the free list and the row order, runs no observer, and a query taken before `restore` sees the restored rows. `restoreResource` overwrites an inserted resource or inserts one; it takes only a resource with a stable id and the bytes of its size. A broken precondition is an `OLY_ASSERT` naming the operation. `Engine::save` and `Engine::restore` are the way a game reaches them.

## Entity handles

### `Entity`

```cpp
struct Entity {
  uint32_t index;
  uint32_t generation;

  friend bool operator==(Entity, Entity) = default;
};
```

`entity.index` is the slot of the entity. `entity.generation` grows each time the slot is reused, so an old handle differs from the new one. Compare handles with `==`; `oly::ecs::EntityHash` hashes them for `std::unordered_map`. Store a handle in a component with an `entity` field in the schema and check it each time you use it:

```
# game.oly
component Follower { leader: entity, distance: f32 }
```

```cpp
void followLeader(oly::app::Query<const Follower> followers, oly::app::Commands commands) {
  followers.each([&](oly::ecs::Entity entity, const Follower& follower) {
    if (!commands.isAlive(follower.leader)) {
      commands.destroy(entity);
    }
  });
}

OLY_SYSTEM(followLeader);
```

### `NullEntity`

```cpp
inline constexpr Entity NullEntity{UINT32_MAX, 0};
```

"No entity". It is never alive.

## CommandBuffer

### `World::commands`

```cpp
CommandBuffer commands();
```

Creates a `CommandBuffer` for this `World`. The buffer can only be flushed into this `World` and must not outlive it.

### `World::flush`

```cpp
void flush(CommandBuffer& commandBuffer);
```

Applies the commands with one transition per entity and leaves the buffer empty. Commands for stale handles are ignored. Stops with `OLY_ASSERT` with `flush during iteration=<n>` while a query iterates and with `flush of a buffer created by another World` for a buffer of another `World`. How the commands combine: [How deferred changes combine](../../explanation/concepts/world-and-entities.md#how-deferred-changes-combine).

```cpp
oly::ecs::CommandBuffer commands = world.commands();

world.query<const Health>().each([&](oly::ecs::Entity entity, const Health& health) {
  if (health.value <= 0) {
    commands.destroy(entity);
  }
});

world.flush(commands);
```

### `CommandBuffer::add`, `CommandBuffer::remove`, `CommandBuffer::destroy`

```cpp
template <class T>
void add(Entity entity, T&& value);
template <class T>
void remove(Entity entity);
void destroy(Entity entity);
```

Record a command; nothing changes until the flush.

```cpp
oly::ecs::Entity bullet = commands.spawn();
commands.add(bullet, Position{10.0f, 10.0f});
commands.add(bullet, Bullet{});
```

### `CommandBuffer::empty`, `CommandBuffer::commandCount`

```cpp
bool empty() const noexcept;
size_t commandCount() const noexcept;
```

`commandCount()` is the number of recorded commands, and `empty()` is `commandCount() == 0`. A flushed buffer is empty.

### `CommandBuffer::clear`

```cpp
void clear() noexcept;
```

Drops every recorded command, destroys their payloads and forgets the spawned handles. Use it to discard a buffer without flushing it.

## React to changes: observers

When each observer runs and what it may do: [When observers run](../../explanation/concepts/world-and-entities.md#when-observers-run).

### `ObserverFunction`

```cpp
using ObserverFunction = void (*)(ObserverContext& context);
```

A plain function pointer, so it captures nothing. Pass data through `userData`.

```cpp
void destroyFollower(oly::ecs::ObserverContext& context) {
  const Leader& leader = context.world().get<Leader>(context.entity());

  if (context.world().isAlive(leader.follower)) {
    context.commands().destroy(leader.follower);
  }
}
```

### `World::onAdd`, `World::onRemove`

```cpp
template <class T>
ObserverId onAdd(ObserverFunction function, void* userData = nullptr);
template <class T>
ObserverId onRemove(ObserverFunction function, void* userData = nullptr);
```

Register `function` to run when an entity gains (`onAdd`) or loses (`onRemove`) `T`. Observers of one component and kind run in registration order. Stops with `OLY_ASSERT` (`onAdd type=<T> during iteration=<n>`, `onRemove type=<T> during iteration=<n>`) when called during an iteration or inside an observer.

```cpp
engine.world().onRemove<Leader>(destroyFollower);
```

### `World::observeById`

```cpp
ObserverId observeById(ObserverKind kind, ComponentId componentId, ObserverFunction function, void* userData = nullptr);
```

The registration by `ComponentId`. Stops with `observeById type=<name> during iteration=<n>` in the same cases as `onAdd`.

### `World::removeObserver`

```cpp
void removeObserver(ObserverId observer);
```

Stops the observer. Stops with `OLY_ASSERT` (`removeObserver id=<n> during iteration=<n>`) during an iteration or inside an observer, and with `removeObserver id=<n>: unknown or already removed` for an id that was removed or never returned by this `World`.

### `ObserverId`, `ObserverKind`

```cpp
using ObserverId = uint32_t;
enum class ObserverKind : uint8_t { OnAdd, OnRemove };
```

An `ObserverId` is valid until `removeObserver`; ids are never reused. `ObserverKind::OnAdd` runs after the component is in place, and `ObserverKind::OnRemove` runs before it leaves.

### `ObserverContext`

```cpp
World& world() const noexcept;
Entity entity() const noexcept;
ComponentId componentId() const noexcept;
void* userData() const noexcept;
CommandBuffer& commands() const noexcept;
```

Valid only during the observer call. `userData()` is the second argument of `onAdd`, `onRemove` or `observeById`. `commands()` is the only way to change structure from an observer; the `World` applies it before the call that triggered the observer returns.

## Implied components

### `World::imply`

```cpp
template <class T, class Implied>
void imply();
```

Adding `T` also adds `Implied`, value-initialized, in the same change. Removing `T` removes `Implied` once no component left implies it. `T` and `Implied` must differ, and `Implied` must be default constructible without throwing (compile errors). Stops with `OLY_ASSERT` (`imply type=<T> during iteration=<n>`) during an iteration, and with `imply type=<T> after an archetype contains it` when an entity already has `T`. The rules: [Implied components](../../explanation/concepts/world-and-entities.md#implied-components).

```cpp
world.imply<Position, WorldTransform>();
```

The `essentials2d` and `essentials3d` plugins do this for you.

## Resources

A resource is one object per type owned by the `World`, for state that belongs to no entity. It is not a component: it has no archetype and no observer, and it is never in a query.

### `World::insertResource`, `World::resource`, `World::tryResource`

```cpp
#include "oly/ecs/resource.hpp"

template <class T>
std::remove_cvref_t<T>& insertResource(T&& value);
template <class T>
T& resource();
template <class T>
T* tryResource() noexcept;
void* tryResourceById(ResourceId id) noexcept;
```

`insertResource` moves or copies `value` into the `World` and returns it. The address never changes until the `World` is destroyed, which destroys the resources in reverse insertion order. Inserting a type twice stops with `OLY_ASSERT` (`insertResource type=<T> already inserted`); with asserts off, the second call keeps the first resource, destroys the new value and returns the first. `resource` stops with `resource type=<T> not inserted` when the type is missing; `tryResource` returns `nullptr` instead. `tryResourceById` answers for an id that was never inserted, or is beyond the registry, with `nullptr`.

`resourceId<T>()` is dense, assigned on the first call for each type, and ignores `const`, `volatile` and references. It depends on the order of those calls, so it is not for persisting. `resourceName(id)` is the name of `resourceInfo(id)` and `registeredResourceCount()` the number of ids assigned.

### `resourceInfo`, `findResourceId`, `World::insertedResources`

```cpp
struct ResourceInfo {
  std::string_view name;
  core::StableId stableId;
  uint32_t size;
  uint32_t alignment;
};

const ResourceInfo& resourceInfo(ResourceId id);
std::optional<ResourceId> findResourceId(core::StableId stableId) noexcept;

std::span<const ResourceId> World::insertedResources() const noexcept;
```

A resource declared in an `.oly` has its qualified name as `name` and that name's stable id; any other has the C++ type name and `core::NoStableId`. `resourceInfo` does not check that `id` is below `registeredResourceCount()`. `findResourceId` returns the id of a resource registered with that stable id, and a schema resource registers on its first `resourceId<T>()`. Two types with one stable id stop with `OLY_ASSERT` (`registerResource: stable id of "<name>" is shared by <T> and <U>`). `insertedResources` lists the `ResourceId`s the `World` holds, in insertion order, and the span is valid until the next `insertResource`.

```cpp
world.insertResource(Score{0});
world.resource<Score>().value += 10;
```

## Component identity

### `componentId`, `findComponentId`

```cpp
template <class T>
ComponentId componentId();
std::optional<ComponentId> findComponentId(core::StableId stableId) noexcept;
```

`componentId<T>()` is dense, assigned on the first call for each type, and ignores `const`, `volatile` and references. It depends on the order of those calls, so it is not for persisting. A type the schema generates specializes `core::Identity<T>`: its `TypeInfo::name` is then the qualified name (`<namespace>::<Name>`) and `TypeInfo::stableId` the 64-bit FNV-1a of that name; any other type has `core::NoStableId` and its C++ name. `findComponentId` returns the `ComponentId` of a registered type with that stable id, or `std::nullopt`. Two types that declare the same qualified name stop with `OLY_ASSERT` (`registerType: stable id of "<name>" is shared by <C++ type> and <C++ type>`).

## Debugging the world

How to use these calls in tests: [Debug the world](../../how-to/debug-the-world.md).

### `checkInvariants`

```cpp
#include "oly/ecs/diagnostics.hpp"

bool checkInvariants(const World& world, std::string* why = nullptr);
```

Checks the structural invariants of the `World` (I-1 and I-3 to I-14) and returns `false` on the first one that fails. With `why`, it writes the invariant and the object to it, for example `I-3 e=4:1`.

### `stats`

```cpp
WorldStats stats(const World& world);
```

Returns `archetypeCount`, `liveEntities`, one `ArchetypeStats` per archetype (`count`, `capacity`, `columnBytes`, `idleBytes` and more), a `histogram` of archetype sizes and `signatureLookups`.
