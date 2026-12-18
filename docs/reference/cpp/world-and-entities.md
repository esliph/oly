# World and entities in C++

[Reference](../../README.md#reference) · Contract: [Changes and validity](../contract/changes.md) · TypeScript: [World and entities in TypeScript](../typescript/world-and-entities.md)

Headers: `oly/ecs/world.hpp`, `oly/ecs/entity.hpp`, `oly/ecs/command_buffer.hpp`, `oly/ecs/observer.hpp`, `oly/ecs/resource.hpp`, `oly/ecs/component.hpp`, `oly/ecs/snapshot.hpp`, `oly/ecs/diagnostics.hpp` and `oly/capi/world.hpp`. Which calls are direct and which are deferred, what stays valid and when observers run: [Changes and validity](../contract/changes.md). The calls of a system's `Commands` and of a context: [Engine and systems in C++](engine-and-systems.md#commands).

## Where the World comes from

### `World`

```cpp
World();
~World();
World(const World&) = delete;
World& operator=(const World&) = delete;
```

The entities, their components and the resources. A game's `main`, a test or a tool creates it, before the `Engine` that uses it, so it outlives the `Engine`; a system, a handler, a task or a hook uses its parameters or its context instead. The ECS works alone, with no `Engine`:

```cpp
#include "oly/ecs/world.hpp"

struct Position {
  float x;
  float y;
};

struct Velocity {
  float x;
  float y;
};

struct Frozen {};

oly::ecs::World world;

world.spawn(Position{0.0f, 0.0f}, Velocity{1.0f, 2.0f});

world.query<Position, const Velocity>(oly::ecs::Without<Frozen>{}).each([](Position& position, const Velocity& velocity) {
  position.x += velocity.x;
  position.y += velocity.y;
});

oly::ecs::CommandBuffer commands = world.commands();

world.query<const Position>().each([&](oly::ecs::Entity entity, const Position& position) {
  if (position.x > 100.0f) {
    commands.destroy(entity);
  }
});

world.flush(commands);
```

### `Engine::world`

```cpp
ecs::World& world() noexcept;
```

The `World` the `Engine` was created with ([`Engine`](engine-and-systems.md#engine)).

### `oly::capi::worldOf`

```cpp
#include "oly/capi/world.hpp"

oly::ecs::World& worldOf(OlyWorld* world) noexcept;
```

The `World` behind a C API handle, for C++ code a client calls ([Export your own C functions](../../how-to/web/export-your-own-c-functions.md)).

## Create entities

### `World::spawn`

```cpp
Entity spawn();
template <class... Ts>
Entity spawn(Ts&&... components);
```

`spawn()` creates an entity with no component. `spawn(components...)` creates it in its final archetype, with no intermediate move; lvalues are copied, a tag is an empty struct, and a component written `{}` has every field zero. A repeated type does not compile. Stops with `OLY_ASSERT` while the `World` iterates (`spawn during iteration=<n>`). `DirectContext::spawn` calls it; `Commands::spawn` and `CommandBuffer::spawn` defer it.

```cpp
const oly::ecs::Entity player = engine.world().spawn(game::Player{}, oly::essentials2d::Position{100.0f, 50.0f}, game::Health{3});
```

## Read and write values

### `World::get`

```cpp
template <class T>
T& get(Entity entity);
```

A reference to the stored component, to read and write. A tag does not compile (`get<Tag> is not allowed`). A dead entity or one without `T` stops with `OLY_ASSERT` (`get e=<index>:<generation> type=<T>`). The reference is valid until the next structural change ([What stays valid](../contract/changes.md#what-stays-valid)). `get<T>` marks the component as changed and `get<const T>` does not ([Change ticks](../contract/changes.md#change-ticks)). `EngineContext::get` and `Lookup<T>::get` do the same.

### `World::tryGet`

```cpp
template <class T>
T* tryGet(Entity entity) noexcept;
```

As `get`, with `nullptr` for a dead entity or one without `T`. `tryGet<T>` marks and `tryGet<const T>` does not. A tag does not compile (`tryGet<Tag> is not allowed`).

```cpp
if (game::Shield* shield = context.tryGet<game::Shield>(player)) {
  shield->charge = 0.0f;
}
```

### `World::has`

```cpp
template <class T>
bool has(Entity entity) const noexcept;
```

Whether the entity has `T`, tags included; `false` for a dead entity.

### `World::getById`, `World::tryGetById` and `World::hasById`

```cpp
void* getById(Entity entity, ComponentId componentId);
void* tryGetById(Entity entity, ComponentId componentId) noexcept;
const void* tryGetById(Entity entity, ComponentId componentId) const noexcept;
bool hasById(Entity entity, ComponentId componentId) const noexcept;
```

The same three calls by `ComponentId`, for code that does not know the type at compile time. `getById` on a dead entity, an absent component or a tag stops with `OLY_ASSERT` (`getById e=<index>:<generation> type=<name>`). `getById` and the non-`const` `tryGetById` mark the component as changed; the `const` `tryGetById` does not.

### `World::changeTick`, `World::advanceChangeTick` and `World::changeTickOf`

```cpp
Tick changeTick() const noexcept;
Tick advanceChangeTick(uint32_t count);
template <class T>
Tick changeTickOf(Entity entity) const;
```

`changeTick` is the tick an access outside a system marks with; a new `World` starts at 1. `advanceChangeTick` reserves `count` new ticks (`count > 0`), returns the first and leaves `changeTick()` at the last; the `Engine` calls it between the segments of a phase. `changeTickOf` is the tick of one component of one entity; a tag does not compile (`changeTickOf<Tag> is not allowed`), and a dead entity or one without `T` stops with `OLY_ASSERT` (`changeTickOf e=<index>:<generation> type=<T>`). The rules: [Change ticks](../contract/changes.md#change-ticks).

### `World::get` and `World::tryGet` with a tick

```cpp
template <class T>
T& get(Entity entity, Tick tick);
template <class T>
T* tryGet(Entity entity, Tick tick) noexcept;
```

As `get` and `tryGet`, marking with `tick` instead of `changeTick()`. A `tick` above `changeTick()` stops with `OLY_ASSERT` (`get e=<index>:<generation> type=<T> tick=<tick> above the change tick=<tick>`, `tryGet` likewise). `Lookup<T>` calls them with the tick of its system.

## Add and remove components

### `World::add`

```cpp
template <class T>
void add(Entity entity, T&& value);
```

Adds `T` with `value`, or assigns `value` when the entity has `T`. A dead entity or an add while the `World` iterates stops with `OLY_ASSERT` (`add e=<index>:<generation> type=<T>`).

### `World::remove`

```cpp
template <class T>
void remove(Entity entity);
```

Removes `T`, or does nothing when the entity lacks it. A dead entity or a remove while the `World` iterates stops with `OLY_ASSERT` (`remove e=<index>:<generation> type=<T>`), and so does removing an implied component while its implier stays (`remove e=<index>:<generation> type=<T> implied by <Implier>`).

### `World::addById` and `World::removeById`

```cpp
void addById(Entity entity, ComponentId componentId, void* value);
void removeById(Entity entity, ComponentId componentId);
```

The same calls by `ComponentId`. `addById` moves from `value`, which the caller still owns, and ignores it for a tag. `DirectContext`, `Commands`, `CommandBuffer` and `BlockCommands` have the same two calls.

## Destroy and check

### `World::destroy`

```cpp
void destroy(Entity entity);
```

Destroys the entity. A dead entity or a destroy while the `World` iterates stops with `OLY_ASSERT` (`destroy e=<index>:<generation> during iteration=<n>`).

### `World::isAlive`

```cpp
bool isAlive(Entity entity) const noexcept;
```

`true` while the entity is alive; `false` for a handle whose entity died, even when its index was reused ([Entity handles](../contract/changes.md#entity-handles)).

### `World::isIterating`

```cpp
bool isIterating() const noexcept;
```

`true` while a query iterates or an observer runs ([Rules while a query iterates](../contract/changes.md#rules-while-a-query-iterates)).

### `World::collectArchetypes`

```cpp
void collectArchetypes(uint32_t idleCollections);
```

Runs one collection. Each call advances the collection count, and removes every archetype, except the empty one, whose table has stayed empty for at least `idleCollections` calls. `0` never removes. A removal clears the archetype's cached edges, its query entries and its signature entry, and frees its id for the next archetype created. It invalidates every `Archetype*`, pointer, span and `RowBlock` into the `World`, so it is a structural change: a call during an iteration or a flush stops with `OLY_ASSERT` (`collectArchetypes during iteration=<n> or a flush applying=<n>`). `Engine::runFixedStep` calls it once per fixed step with `EngineConfig::archetypeIdleCollections` ([Engine](engine-and-systems.md)).

## Entity handles

### `Entity`

```cpp
struct Entity {
  uint32_t index;
  uint32_t generation;

  friend bool operator==(Entity, Entity) = default;
};
```

`index` is the entity's slot, and `generation` grows each time the slot is reused, so an old handle differs from the new one. A component stores a handle in an `entity` field of the schema; check it with `isAlive` before each use.

```cpp
void followLeader(oly::app::Query<const game::Follower> followers, oly::app::Commands commands) {
  followers.each([&](oly::ecs::Entity entity, const game::Follower& follower) {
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

No entity: it is never alive.

### `EntityHash`

```cpp
struct EntityHash {
  static size_t operator()(Entity entity) noexcept;
};
```

The hash of a handle, for `std::unordered_map` and `std::unordered_set`.

## CommandBuffer

A `CommandBuffer` records structural changes and applies them at the flush ([How deferred changes combine](../contract/changes.md#how-deferred-changes-combine)). A system uses its `Commands` parameter, which records into the phase's buffer; code that owns the `World` makes its own.

### `World::commands`

```cpp
CommandBuffer commands();
```

A buffer for this `World`. It must not outlive the `World`.

### `World::flush`

```cpp
void flush(CommandBuffer& commandBuffer);
```

Applies the commands, one transition per entity, and leaves the buffer empty. A command on a stale handle is ignored. Stops with `OLY_ASSERT` while the `World` iterates (`flush during iteration=<n>`) and for a buffer of another `World` (`flush of a buffer created by another World`).

### `CommandBuffer::spawn`

```cpp
Entity spawn();
```

Reserves an index at once and returns the handle; the entity is alive from the flush. Components follow as `add` commands.

```cpp
const oly::ecs::Entity bullet = commands.spawn();

commands.add(bullet, oly::essentials2d::Position{10.0f, 10.0f});
commands.add(bullet, game::Bullet{});
```

### `CommandBuffer::add`, `CommandBuffer::remove` and `CommandBuffer::destroy`

```cpp
template <class T>
void add(Entity entity, T&& value);
template <class T>
void remove(Entity entity);
void destroy(Entity entity);
void addById(Entity entity, ComponentId componentId, void* value);
void removeById(Entity entity, ComponentId componentId);
```

Record a command; nothing changes until the flush.

### `CommandBuffer::append`

```cpp
void append(CommandBuffer& source);
```

Moves every command of `source` after this buffer's, in recording order, with the entities `source` reserved, and leaves `source` empty. Both must come from the same `World`, and be two buffers (`OLY_ASSERT`: `append: the buffers belong to different Worlds`).

### `CommandBuffer::empty` and `CommandBuffer::commandCount`

```cpp
bool empty() const noexcept;
size_t commandCount() const noexcept;
```

`commandCount()` is the number of recorded commands, and `empty()` is `commandCount() == 0`.

### `CommandBuffer::clear`

```cpp
void clear() noexcept;
```

Drops every recorded command and its value, and releases the reserved handles, without a flush.

## React to changes: observers

When observers run, and what they may change: [When observers run](../contract/changes.md#when-observers-run).

### `World::onAdd` and `World::onRemove`

```cpp
template <class T>
ObserverId onAdd(ObserverFunction function, void* userData = nullptr);
template <class T>
ObserverId onRemove(ObserverFunction function, void* userData = nullptr);
```

Registers `function` to run when an entity gains (`onAdd`) or loses (`onRemove`) `T`. A registration while the `World` iterates or inside an observer stops with `OLY_ASSERT` (`observeById type=<T> during iteration=<n>`).

```cpp
void destroyFollower(oly::ecs::ObserverContext& context) {
  const game::Leader& leader = context.world().get<game::Leader>(context.entity());

  if (context.world().isAlive(leader.follower)) {
    context.commands().destroy(leader.follower);
  }
}

engine.world().onRemove<game::Leader>(destroyFollower);
```

### `World::observeById`

```cpp
ObserverId observeById(ObserverKind kind, ComponentId componentId, ObserverFunction function, void* userData = nullptr);
```

The registration by `ComponentId`. An unknown id stops with `OLY_ASSERT` (`observeById: unknown component id=<id>`), with the errors of `onAdd`.

### `World::removeObserver`

```cpp
void removeObserver(ObserverId observer);
```

Removes the observer. Stops with `OLY_ASSERT` while the `World` iterates or inside an observer (`removeObserver id=<id> during iteration=<n>`), and for an id this `World` did not return or already removed (`removeObserver id=<id>: unknown or already removed`).

### `ObserverId`, `ObserverKind` and `ObserverFunction`

```cpp
using ObserverId = uint32_t;
enum class ObserverKind : uint8_t { OnAdd, OnRemove };
using ObserverFunction = void (*)(ObserverContext& context);
```

An `ObserverId` is valid until `removeObserver`, and never reused. An `ObserverFunction` is a plain function pointer: data reaches it through `userData`.

### `ObserverContext`

```cpp
World& world() const noexcept;
Entity entity() const noexcept;
ComponentId componentId() const noexcept;
void* userData() const noexcept;
CommandBuffer& commands() const noexcept;
```

Valid only during the observer call. `userData()` is the pointer given at registration. `commands()` is the only way an observer changes structure.

## Implied components

### `World::imply`

```cpp
template <class T, class Implied>
void imply();
```

Adding `T` also adds `Implied`, value-initialized ([Implied components](../contract/changes.md#implied-components)). `T` and `Implied` must differ (`imply<T, T>: a component cannot imply itself`), and `Implied` must be nothrow default constructible (`imply<T, Implied>: Implied must be nothrow default constructible`), or it does not compile. Stops with `OLY_ASSERT` while the `World` iterates (`imply type=<T> during iteration=<n>`) and once an entity has `T` (`imply type=<T> after an archetype contains it`).

```cpp
world.imply<oly::essentials2d::Position, oly::essentials2d::WorldTransform>();
```

## Resources

A resource is one object per type owned by the `World`, for state that belongs to no entity. It is not a component: it has no archetype and no observer, and it is never in a query.

### `World::insertResource`

```cpp
template <class T>
std::remove_cvref_t<T>& insertResource(T&& value);
```

Moves or copies `value` into the `World` and returns it. Its address does not change until the `World` is destroyed, which destroys the resources in reverse insertion order. A type inserted twice stops with `OLY_ASSERT` (`insertResource type=<T> already inserted`).

```cpp
world.insertResource(game::Score{});
world.resource<game::Score>().kills += 1;
```

### `World::resource` and `World::tryResource`

```cpp
template <class T>
T& resource();
template <class T>
T* tryResource() noexcept;
void* tryResourceById(ResourceId id) noexcept;
```

The inserted resource. `resource` stops with `OLY_ASSERT` when it is not inserted (`resource type=<T> not inserted`); `tryResource` and `tryResourceById` return `nullptr`.

### `World::insertedResources`

```cpp
std::span<const ResourceId> insertedResources() const noexcept;
```

The resources the `World` holds, in insertion order. The span is valid until the next `insertResource`.

### `resourceId` and `ResourceInfo`

```cpp
using ResourceId = uint32_t;

struct ResourceInfo {
  std::string_view name;
  core::StableId stableId;
  uint32_t size;
  uint32_t alignment;
  bool trivial;
};

template <class T>
ResourceId resourceId();
const ResourceInfo& resourceInfo(ResourceId id);
std::string_view resourceName(ResourceId id);
uint32_t registeredResourceCount() noexcept;
std::optional<ResourceId> findResourceId(core::StableId stableId) noexcept;
```

`resourceId<T>()` is given on the first call for each type, ignoring `const`, `volatile` and references; it depends on the order of those calls ([Ids](../contract/schema.md#ids)). A resource of a `.oly` has its qualified name as `name` and that name's stable id; another has its C++ type name and `NoStableId`. `trivial` is `true` for a trivially copyable and destructible type, the only kind a save restores. `resourceInfo` does not check that `id` is below `registeredResourceCount()`. `findResourceId` gives the id registered with a stable id. Two types with one stable id stop with `OLY_ASSERT` (`registerResource: stable id of "<name>" is shared by <T> and <U>`).

## Component identity

### `componentId` and `findComponentId`

```cpp
using ComponentId = uint32_t;

template <class T>
ComponentId componentId();
std::optional<ComponentId> findComponentId(core::StableId stableId) noexcept;
```

`componentId<T>()` is given on the first call for each type, ignoring `const`, `volatile` and references; it depends on the order of those calls ([Ids](../contract/schema.md#ids)). A component needs a `noexcept` move constructor (`component requires a noexcept move constructor (R-TI-3)`) and an alignment of at most 64 (`component requires alignof <= 64 (R-TI-3)`), or it does not compile. A type with an [`Identity`](schema.md#identity) is named by its qualified name and has its stable id; another has its C++ name and `NoStableId`. `findComponentId` gives the id registered with a stable id. Two types with one qualified name stop with `OLY_ASSERT` (`registerType: stable id of "<name>" is shared by <T> and <U>`).

## Image and restore

`Engine::save` and `Engine::restore` use these ([Save and restore](engine-and-systems.md#save-and-restore)); a game calls those.

### `World::image`

```cpp
WorldImage image() const;
uint32_t slotCount() const noexcept;
```

The storage of the `World` as tables, pointing into the `World` until its next structural change. Stops with `OLY_ASSERT` while the `World` iterates (`image: called during iteration=<n>`) and when a `CommandBuffer` holds a reserved entity (`image: e=<index>:<generation> is reserved, flush the command buffer first`). `slotCount()` is the number of entity slots ever created: live, free and retired.

### `WorldImage`, `ArchetypeImage` and `ColumnImage`

```cpp
struct ColumnImage {
  ComponentId component;
  const std::byte* data;
};

struct ArchetypeImage {
  uint32_t id;
  uint64_t emptySince;
  std::vector<ComponentId> signature;
  std::span<const Entity> entities;
  std::vector<ColumnImage> columns;
};

struct WorldImage {
  std::vector<uint32_t> generations;
  std::span<const uint32_t> freeList;
  uint32_t archetypeSlots;
  uint64_t collections;
  std::vector<ArchetypeImage> archetypes;
};
```

| Member | Holds |
|---|---|
| `generations` | the generation of each slot, by index; `UINT32_MAX` for a retired slot |
| `freeList` | the free slots; the next `spawn` takes the back |
| `archetypeSlots` | the ids below it that no archetype of the image holds are free; `restore` reuses them lowest first |
| `collections` | the calls to `World::collectArchetypes` so far |
| `archetypes` | the live archetypes in ascending id, the empty one first (id 0) |
| `id` | the archetype's id |
| `emptySince` | the collection count when the table last became empty; read only when `entities` is empty |
| `signature` | the sorted components of the archetype, tags included |
| `entities` | the archetype's entities, in row order |
| `columns` | one per data component, in `ComponentId` order |
| `data` | the column's values in row order, `rowCount × size` bytes; may be null with no rows |

### `World::restore`

```cpp
void restore(const WorldImage& image);
void restoreResource(ResourceId id, std::span<const std::byte> bytes);
```

`restore` rebuilds the `World` from an image, keeping the handles, the generations, the free list and the row order. It runs no observer, marks every restored component with `changeTick()`, and a query taken before sees the restored rows. The `World` must never have held an entity and have only the empty archetype, and every component of the image must be trivially copyable; the archetype ids must be ascending, below `archetypeSlots`, and the first archetype has id 0. An image that breaks a rule stops with an `OLY_ASSERT` that starts with `restore: `. `restoreResource` overwrites an inserted resource or inserts one, from the bytes of its size; the resource must have a stable id and be trivially copyable (`restoreResource: resource=<name> has no stable id`, `restoreResource: resource=<name> is not trivially copyable`).

## Debugging the world

How to use these calls: [Debug the world](../../how-to/debug-the-world.md).

### `checkInvariants`

```cpp
#include "oly/ecs/diagnostics.hpp"

bool checkInvariants(const World& world, std::string* why = nullptr);
```

Checks the structural invariants I-1 and I-3 to I-16 of the [ECS specification](../../superpowers/specs/2026-10-16-ecs-archetype-spec.md) and returns `false` on the first that fails. With `why`, it writes the invariant and the object, for example `I-3 e=4:1`. It is compiled in every build.

### `stats`

```cpp
struct ArchetypeStats {
  uint32_t id;
  std::vector<ComponentId> signature;
  uint32_t count, capacity, edgeCount;
  size_t columnBytes;
  size_t idleBytes;
  size_t signatureBytes;
  size_t edgeBytes;
};

struct WorldStats {
  uint32_t archetypeCount;
  uint32_t liveEntities;
  std::vector<ArchetypeStats> archetypes;
  std::array<uint32_t, 33> histogram;
  uint64_t signatureLookups;
  uint64_t archetypeRemovals;
};

WorldStats stats(const World& world);
uint64_t archetypeRemovalCount(const World& world);
```

The shape of the `World`. `archetypes` is by id. `columnBytes` is the memory of the archetype's columns and entities at its capacity, and `idleBytes` the part of it beyond `count`. `histogram[0]` counts the empty archetypes, and `histogram[i]` those with a count in `[2^(i-1), 2^i)`. `signatureLookups` counts the archetype lookups by signature. `archetypeCount` and `archetypes` list the live archetypes only. `archetypeRemovals`, and `archetypeRemovalCount`, count the archetypes `collectArchetypes` removed since the `World` was created; a save does not keep it.
