#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <new>
#include <span>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "oly/core/assert.hpp"
#include "oly/core/small_map.hpp"
#include "oly/ecs/command_buffer.hpp"
#include "oly/ecs/component.hpp"
#include "oly/ecs/detail/archetype.hpp"
#include "oly/ecs/detail/entity_store.hpp"
#include "oly/ecs/detail/implication_table.hpp"
#include "oly/ecs/detail/observer_registry.hpp"
#include "oly/ecs/detail/query_cache.hpp"
#include "oly/ecs/detail/table.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/ecs/entity.hpp"
#include "oly/ecs/observer.hpp"
#include "oly/ecs/query.hpp"
#include "oly/ecs/query_by_id.hpp"
#include "oly/ecs/resource.hpp"
#include "oly/ecs/snapshot.hpp"
#include "oly/ecs/tick.hpp"

namespace oly::ecs {
  namespace detail {
    template <class...>
    inline constexpr bool distinctTypes = true;
    template <class T, class... Rest>
    inline constexpr bool distinctTypes<T, Rest...> = (!(std::is_same_v<T, Rest> || ...)) && distinctTypes<Rest...>;

    template <class... Us>
    void addFilter(std::vector<ComponentId>& with, std::vector<ComponentId>&, With<Us...>) {
      (with.push_back(componentId<Us>()), ...);
    }
    template <class... Us>
    void addFilter(std::vector<ComponentId>&, std::vector<ComponentId>& without, Without<Us...>) {
      (without.push_back(componentId<Us>()), ...);
    }
    template <class T>
    void addFilter(std::vector<ComponentId>& with, std::vector<ComponentId>&, Changed<T>) {
      static_assert(!std::is_empty_v<T>, "Changed<T> needs a data component, not a tag");
      with.push_back(componentId<T>());
    }

    template <class>
    inline constexpr bool isChanged = false;
    template <class T>
    inline constexpr bool isChanged<Changed<T>> = true;

    template <class Filter>
    void noteChanged(ComponentId&, Filter) {}
    template <class T>
    void noteChanged(ComponentId& changed, Changed<T>) {
      changed = componentId<T>();
    }
    inline void sortUnique(std::vector<ComponentId>& ids) {
      std::sort(ids.begin(), ids.end());
      ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    }

    struct WorldTestAccess;
  }

  class World {
   private:
    friend struct detail::WorldTestAccess;
    friend bool checkInvariants(const World& world, std::string* why);
    friend WorldStats stats(const World& world);
    friend uint64_t signatureLookupCount(const World& world);
    friend uint32_t archetypeCount(const World& world);
    friend uint64_t archetypeRemovalCount(const World& world);

    struct QueryKey {
      std::vector<uint64_t> components; // (componentId << 1) | readOnly, in the order of Ts (or read followed by write)
      detail::Signature with, without;
      ComponentId changed = detail::NoComponent;

      auto operator<=>(const QueryKey&) const = default;
    };

    detail::EntityStore store_;
    std::vector<std::unique_ptr<detail::Archetype>> archetypes_;
    std::unordered_map<detail::Signature, detail::Archetype*, detail::SignatureHash> bySignature_;
    std::vector<core::SmallMap<detail::ArchetypeId, uint16_t>> componentIndex_; // [componentId]: archetype → column (NoColumn for tags)

    std::atomic<uint32_t> iterating_ = 0;
    Tick changeTick_ = 1; // changes only between segments of a phase, on the frame thread
    mutable uint64_t signatureLookups_ = 0;

    std::map<QueryKey, std::unique_ptr<detail::QueryCacheBase>> queryCache_;
    std::map<QueryKey, std::unique_ptr<QueryById>> queryByIdCache_; // separate: the static_cast of queryCache_ would mix up the types
    std::vector<detail::QueryCacheBase*> queries_;

    std::unordered_map<uint64_t, detail::Edge> jumpEdges_; // (source.id << 32) | destination.id

    std::vector<detail::ArchetypeId> freeIds_; // the empty slots of archetypes_, in descending order: back() is the lowest, the next one reused
    std::vector<detail::Archetype*> idle_; // empty archetypes, but the root, waiting for their collection
    uint64_t collections_ = 0; // calls to collectArchetypes
    uint64_t archetypeRemovals_ = 0;

    detail::ImplicationTable implications_;
    detail::ObserverRegistry observers_;
    CommandBuffer deferred_; // what observers record into
    CommandBuffer applying_; // what applyDeferred is flushing, so observers of that flush record into deferred_
    std::vector<std::pair<Entity, ComponentId>> pendingOnAdd_; // a flush runs on add after its last transition (R-OB-7)
    detail::ResourceStore resources_; // declared last: the resources are destroyed first, while the rest of the World is intact

   public:
    World();
    ~World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    // Structural changes (spawn, destroy, add, remove, the ById variants and flush) are a contract error
    // during an iteration and, except for spawn and flush, on a dead entity (OLY_ASSERT). Each one invalidates
    // pointers and spans of any entity (R-API-1); only Entity is a stable handle.
    Entity spawn();
    // Born directly in the final archetype. Lvalues are copied.
    template <class... Ts>
    Entity spawn(Ts&&... components);
    void destroy(Entity entity);
    bool isAlive(Entity entity) const noexcept {
      return store_.isAlive(entity);
    }
    bool isIterating() const noexcept {
      return iterationDepth() > 0;
    }
    // Entity slots ever created, live, free and retired ones included.
    uint32_t slotCount() const noexcept {
      return store_.slotCount();
    }

    // The tables, the allocator and the archetypes in ascending id, pointing into this World until its next structural
    // change. A reserved entity (a CommandBuffer holds it) is a contract error (OLY_ASSERT): flush first.
    WorldImage image() const;
    // Removes every archetype, except the empty one, whose table has stayed empty for at least `idleCollections` calls; 0 never
    // removes. Invalidates every pointer, span and RowBlock into the World. A contract error during an iteration or a flush.
    // Engine::runFixedStep calls it once per step.
    void collectArchetypes(uint32_t idleCollections);
    // Rebuilds the World from an image. The World must never have held an entity and have only the empty archetype. Every
    // component the image names must be trivially copyable (OLY_ASSERT). Runs no observer; a query taken before sees the rows.
    void restore(const WorldImage& image);
    // Overwrites an inserted resource or inserts one: only a resource with a stable id, with the bytes of its size.
    void restoreResource(ResourceId id, std::span<const std::byte> bytes);

    template <class T>
    void add(Entity entity, T&& value); // or assigns, if it already has T
    template <class T>
    void remove(Entity entity); // no effect if the entity does not have T
    template <class T>
    bool has(Entity entity) const noexcept;
    template <class T>
    T& get(Entity entity); // OLY_ASSERT if the entity is dead or does not have T
    template <class T>
    T* tryGet(Entity entity) noexcept; // nullptr if the entity is dead or does not have T
    // The mutable forms mark the component as changed at the change tick (the `tick` overloads at the given one, which must
    // not be above changeTick()); the const ones (`get<const T>`) never mark.
    template <class T>
    T& get(Entity entity, Tick tick);
    template <class T>
    T* tryGet(Entity entity, Tick tick) noexcept;

    // The tick a write outside a system carries. A new World starts at 1.
    Tick changeTick() const noexcept {
      return changeTick_;
    }
    // Reserves `count` new ticks (count > 0): returns the first and leaves changeTick() at the last.
    Tick advanceChangeTick(uint32_t count);
    // The tick of the entity's component, OLY_ASSERT if the entity is dead or does not have T.
    template <class T>
    Tick changeTickOf(Entity entity) const;

    void addById(Entity entity, ComponentId componentId, void* value); // moves from `value` (the caller still owns the moved-from object); ignored for tags
    void removeById(Entity entity, ComponentId componentId);

    // The buffer can only be applied to this World (OLY_ASSERT on flush) and must not outlive it.
    CommandBuffer commands() {
      return CommandBuffer(store_);
    }
    // Two passes (R-CB-3): groups by entity and makes a single transition to the final archetype.
    // Commands for stale handles are ignored; the buffer ends up empty.
    void flush(CommandBuffer& commandBuffer);

    // Lifecycle observers (R-OB-1..8). On add runs after the component is in place; on remove runs before it
    // leaves, and destroy runs it for every observed component. Assigning an existing data component through add
    // runs on remove (old value) then on add (new value); direct writes through get or a query are not observed.
    // Observers of one component and kind run in registration order. Registering or removing an observer during
    // an iteration or inside an observer is a contract error (OLY_ASSERT), and so is removing an unknown id.
    template <class T>
    ObserverId onAdd(ObserverFunction function, void* userData = nullptr);
    template <class T>
    ObserverId onRemove(ObserverFunction function, void* userData = nullptr);
    ObserverId observeById(ObserverKind kind, ComponentId componentId, ObserverFunction function, void* userData = nullptr);
    void removeObserver(ObserverId observer);

    // Adding T also adds Implied, value-initialized, in the same transition (R-IM-2); removing T removes it again
    // once no component left implies it (R-IM-3). Transitive; a cycle closes to one set. Registered before any
    // archetype contains T (R-IM-1). Removing Implied while T stays is a contract error (R-IM-4).
    template <class T, class Implied>
    void imply();

    // One object per type, owned by the World, with an address that never changes until ~World, which destroys the
    // resources in reverse insertion order. Inserting a type twice is a contract error (OLY_ASSERT). A resource is not
    // a component: it has no archetype and no observer, and it is never in a query.
    template <class T>
    std::remove_cvref_t<T>& insertResource(T&& value);
    template <class T>
    T& resource(); // OLY_ASSERT when not inserted
    template <class T>
    T* tryResource() noexcept;
    void* tryResourceById(ResourceId id) noexcept {
      return resources_.find(id);
    }
    // In insertion order; the span is valid until the next insertResource.
    std::span<const ResourceId> insertedResources() const noexcept {
      return resources_.insertionOrder();
    }

    // Cached by (Ts..., filters): same instance for the same combination, valid while the World exists.
    template <class... Ts, class... Filters>
    Query<Ts...>& query(Filters... filters);

    // Query by ComponentId, cached by spec (read/write keep the given order), valid while the World exists.
    QueryById& queryById(const QueryByIdSpec& spec);

    // Asserts if the entity is dead or the component is absent (a tag is also an error).
    void* getById(Entity entity, ComponentId componentId);

    // Marks the component as changed at the change tick.
    void* tryGetById(Entity entity, ComponentId componentId) noexcept {
      return tryGetById(entity, componentId, changeTick_);
    }
    void* tryGetById(Entity entity, ComponentId componentId, Tick tick) noexcept {
      uint32_t row = 0;
      detail::Column* column = locate(entity, componentId, row);

      if (!column) {
        return nullptr;
      }

      column->markRow(row, tick);
      return column->at(row);
    }
    const void* tryGetById(Entity entity, ComponentId componentId) const noexcept {
      uint32_t row = 0;
      const detail::Column* column = locate(entity, componentId, row);

      return column ? column->at(row) : nullptr;
    }

    bool hasById(Entity entity, ComponentId componentId) const noexcept {
      if (!store_.isAlive(entity) || componentId >= componentIndex_.size()) {
        return false;
      }

      return componentIndex_[componentId].find(store_.record(entity.index).archetype->id) != nullptr;
    }

   private:
    // The column holding `componentId` of the entity and its row; nullptr if the entity is dead or lacks a data component.
    detail::Column* locate(Entity entity, ComponentId componentId, uint32_t& row) const noexcept {
      if (!store_.isAlive(entity)) {
        return nullptr;
      }
      if (componentId >= componentIndex_.size()) {
        return nullptr;
      }

      const detail::EntityRecord& record = store_.record(entity.index);
      const uint16_t* column = componentIndex_[componentId].find(record.archetype->id);

      if (!column || *column == detail::NoColumn) {
        return nullptr;
      }

      row = record.row;
      return &record.archetype->table.column(*column);
    }

    // Relaxed: a structural change and checkInvariants run on the frame thread after the pool's join, which orders every
    // decrement of the queries that ran on other threads before them.
    uint32_t iterationDepth() const noexcept {
      return iterating_.load(std::memory_order_relaxed);
    }

    // Oracle without coalescing: applies each command in recording order and clears the buffer.
    void flushSequential(CommandBuffer& commandBuffer);
    void flushWithoutDeferred(CommandBuffer& commandBuffer);
    // Flushes what observers recorded until nothing is pending. Not reentrant (asserted): flushWithoutDeferred, the one
    // path it runs, leaves the commands its observers record in deferred_ for the next turn of the loop.
    // Out of line: inlined, the CommandBuffer temporary of its swap gave every addById a 200-byte frame.
    [[gnu::noinline]] void applyDeferred();

    // notifyAll and notifyDifference take one IterationGuard for the whole batch; the caller holds none.
    void notifyAll(ObserverKind kind, Entity entity, const detail::Signature& signature);
    // Runs `kind` for each component of `having` absent from `lacking`: `first` before the others, which follow in
    // ComponentId order.
    void notifyDifference(ObserverKind kind, Entity entity, const detail::Signature& having, const detail::Signature& lacking, ComponentId first);
    // The caller holds an IterationGuard.
    void runObservers(ObserverKind kind, Entity entity, ComponentId componentId);
    void runPendingOnAdd();
    // Returns whether an observer ran (the caller then owes applyDeferred).
    bool destroyNotifying(Entity entity);
    // add of a component the entity has, and the cached-edge add and remove, when observers or implied columns are
    // involved. Kept out of line so the plain path keeps the base cost: inlined, they made addById spill its
    // arguments around moveEntity and lose its tail call (perf review of 2026-11-16).
    [[gnu::noinline]] void replaceNotifying(Entity entity, ComponentId componentId, void* value);
    [[gnu::noinline]] void addWithEdgeWork(Entity entity, detail::EntityRecord& record, const detail::Archetype& source, const detail::Edge& edge, ComponentId componentId, void* value);
    [[gnu::noinline]] void removeNotifying(Entity entity, const detail::Archetype& source, const detail::Edge& edge, ComponentId componentId);
    void refreshObservedFlags();
    // Records that the table of `archetype` just became empty. Out of line: the callers are the hot path of destroy and move.
    [[gnu::noinline]] void noteEmptied(detail::Archetype& archetype);
    void removeArchetype(detail::Archetype& archetype);

    detail::Archetype* findOrCreate(detail::Signature signature);
    // Makes the archetype in slot `id`, which is the end of archetypes_ or an empty slot the caller took from freeIds_ or from restore.
    detail::Archetype* createArchetype(detail::ArchetypeId id, detail::Signature signature);
    // Out of line on purpose: inlined into spawn<Ts...>, the signature copy trips a false -Warray-bounds in GCC release
    // builds.
    detail::Archetype* findOrCreateClosure(const detail::Signature& signature);
    uint32_t moveEntity(Entity entity, detail::EntityRecord& record, detail::Archetype& destination, const detail::Edge& edge);

    detail::QueryCacheBase* registerQuery(QueryKey key, std::unique_ptr<detail::QueryCacheBase> query);
    const core::SmallMap<detail::ArchetypeId, uint16_t>* smallestIndex(const detail::Signature& with) const;

    // When removing, `componentId` must be in source.signature (the caller checks). `entity` only names the
    // entity in the R-IM-4 assert.
    const detail::Edge& edgeFor(detail::Archetype& source, ComponentId componentId, bool adding, Entity entity);
    // The destination of `source` after `changed`, closed under implication (`added` as in ImplicationTable::resolve);
    // asserts R-IM-4 for each component of `source` that `changed` lacks while one of its impliers stays (in `source` and in the result).
    detail::Signature resolveSignature(const detail::Signature& source, detail::Signature changed, Entity entity, std::span<const ComponentId> added = {}) const;
    void initializeImplied(detail::Archetype& archetype, uint32_t row, const detail::Signature& constructed);
    const detail::Edge& jumpEdge(detail::Archetype& source, detail::Archetype& destination);

    void materialize(Entity reserved);
    void destroyOrRelease(Entity entity, bool alive); // a reserved (not alive) entity only returns the index
    // The row is born dead if the entity was reserved. `edge` nullptr: reserved or already in `destination`.
    uint32_t transitionTo(Entity entity, detail::EntityRecord& record, detail::Archetype& destination, const detail::Edge* edge);

    Entity place(detail::Archetype& archetype); // the row is born dead: the caller constructs the columns
    detail::Archetype& root() noexcept {
      return *archetypes_[0];
    }

    bool checkInvariants(std::string* why) const;
    bool checkArchetypes(std::string* why) const;
    bool checkRows(const detail::Archetype& archetype, std::string* why) const;
    bool checkTicks(const detail::Archetype& archetype, std::string* why) const;
    bool checkRecords(std::string* why) const;
    bool checkFreeList(std::string* why) const;
    bool checkComponentIndex(std::string* why) const;
    bool checkQueries(std::string* why) const;
    bool checkEdges(std::string* why) const;
    bool checkRemoval(std::string* why) const;
    bool checkObservedFlags(std::string* why) const;
    bool checkImplications(std::string* why) const;
    bool checkResources(std::string* why) const;
  };

  template <class... Ts>
  Entity World::spawn(Ts&&... components) {
    static_assert(detail::distinctTypes<std::remove_cvref_t<Ts>...>, "spawn<Ts...>: repeated types");
    OLY_ASSERT(iterationDepth() == 0, "spawn during iteration=%u", iterationDepth());

    detail::Signature signature{componentId<Ts>()...};
    std::sort(signature.begin(), signature.end());
    const bool hasImplications = !implications_.empty();
    detail::Archetype* archetype = hasImplications ? findOrCreateClosure(signature) : findOrCreate(std::move(signature));
    Entity entity = place(*archetype);

    const uint32_t row = store_.record(entity.index).row;
    (
      [&] {
        using U = std::remove_cvref_t<Ts>;

        if constexpr (!std::is_empty_v<U>) {
          void* slot = archetype->table.column(detail::columnOf(*archetype, componentId<U>())).at(row);
          ::new (slot) U(std::forward<Ts>(components));
        }
      }(),
      ...);

    if (hasImplications) {
      initializeImplied(*archetype, row, signature);
    }

    if (archetype->observed & detail::ObservedOnAdd) {
      notifyAll(ObserverKind::OnAdd, entity, archetype->signature);
      applyDeferred();
    }

    return entity;
  }

  template <class T>
  void World::add(Entity entity, T&& value) {
    using U = std::remove_cvref_t<T>;
    const ComponentId componentId = oly::ecs::componentId<U>();
    OLY_ASSERT(isAlive(entity) && iterationDepth() == 0, "add e=%u:%u type=%.*s", entity.index, entity.generation,
               int(typeInfo(componentId).name.size()), typeInfo(componentId).name.data());

    if constexpr (std::is_empty_v<U>) {
      addById(entity, componentId, nullptr);
    } else {
      // Temporary built BEFORE any structural change: `value` may point
      // into the World itself (e.g. get<B>(another)).
      U temporary(std::forward<T>(value));
      addById(entity, componentId, &temporary);
    }
  }

  template <class T>
  void World::remove(Entity entity) {
    const ComponentId componentId = oly::ecs::componentId<T>();
    OLY_ASSERT(isAlive(entity), "remove e=%u:%u type=%.*s", entity.index, entity.generation, int(typeInfo(componentId).name.size()),
               typeInfo(componentId).name.data());

    removeById(entity, componentId);
  }

  template <class T>
  ObserverId World::onAdd(ObserverFunction function, void* userData) {
    const ComponentId componentId = oly::ecs::componentId<T>();
    OLY_ASSERT(iterationDepth() == 0, "onAdd type=%.*s during iteration=%u", int(typeInfo(componentId).name.size()), typeInfo(componentId).name.data(),
               iterationDepth());

    return observeById(ObserverKind::OnAdd, componentId, function, userData);
  }

  template <class T>
  ObserverId World::onRemove(ObserverFunction function, void* userData) {
    const ComponentId componentId = oly::ecs::componentId<T>();
    OLY_ASSERT(iterationDepth() == 0, "onRemove type=%.*s during iteration=%u", int(typeInfo(componentId).name.size()), typeInfo(componentId).name.data(),
               iterationDepth());

    return observeById(ObserverKind::OnRemove, componentId, function, userData);
  }

  template <class T, class Implied>
  void World::imply() {
    static_assert(!std::is_same_v<std::remove_cvref_t<T>, std::remove_cvref_t<Implied>>, "imply<T, T>: a component cannot imply itself");
    static_assert(std::is_nothrow_default_constructible_v<std::remove_cvref_t<Implied>>, "imply<T, Implied>: Implied must be nothrow default constructible");
    using U = std::remove_cvref_t<Implied>;
    const ComponentId implying = componentId<T>(), implied = componentId<U>();
    OLY_ASSERT(iterationDepth() == 0, "imply type=%.*s during iteration=%u", int(typeInfo(implying).name.size()), typeInfo(implying).name.data(), iterationDepth());
    OLY_ASSERT(implying >= componentIndex_.size() || componentIndex_[implying].size() == 0, "imply type=%.*s after an archetype contains it",
               int(typeInfo(implying).name.size()), typeInfo(implying).name.data());

    implications_.add(implying, implied, [](void* slot) noexcept { ::new (slot) U(); });
  }

  template <class T>
  bool World::has(Entity entity) const noexcept {
    return hasById(entity, componentId<T>());
  }

  template <class T>
  T& World::get(Entity entity) {
    using U = std::remove_cvref_t<T>;
    static_assert(!std::is_empty_v<U>, "get<Tag> is not allowed");
    const ComponentId componentId = oly::ecs::componentId<U>();
    OLY_ASSERT(isAlive(entity) && hasById(entity, componentId), "get e=%u:%u type=%.*s", entity.index, entity.generation,
               int(typeInfo(componentId).name.size()), typeInfo(componentId).name.data());

    if constexpr (std::is_const_v<T>) {
      return *static_cast<const U*>(std::as_const(*this).tryGetById(entity, componentId));
    } else {
      return *static_cast<U*>(tryGetById(entity, componentId));
    }
  }

  template <class T>
  T& World::get(Entity entity, Tick tick) {
    using U = std::remove_cvref_t<T>;
    static_assert(!std::is_empty_v<U>, "get<Tag> is not allowed");
    const ComponentId componentId = oly::ecs::componentId<U>();
    OLY_ASSERT(isAlive(entity) && hasById(entity, componentId), "get e=%u:%u type=%.*s", entity.index, entity.generation,
               int(typeInfo(componentId).name.size()), typeInfo(componentId).name.data());
    OLY_ASSERT(tick <= changeTick_, "get e=%u:%u type=%.*s tick=%llu above the change tick=%llu", entity.index, entity.generation,
               int(typeInfo(componentId).name.size()), typeInfo(componentId).name.data(), static_cast<unsigned long long>(tick),
               static_cast<unsigned long long>(changeTick_));

    if constexpr (std::is_const_v<T>) {
      return *static_cast<const U*>(std::as_const(*this).tryGetById(entity, componentId));
    } else {
      return *static_cast<U*>(tryGetById(entity, componentId, tick));
    }
  }

  template <class T>
  T* World::tryGet(Entity entity) noexcept {
    using U = std::remove_cvref_t<T>;
    static_assert(!std::is_empty_v<U>, "tryGet<Tag> is not allowed");

    if constexpr (std::is_const_v<T>) {
      return static_cast<const U*>(std::as_const(*this).tryGetById(entity, componentId<U>()));
    } else {
      return static_cast<U*>(tryGetById(entity, componentId<U>()));
    }
  }

  template <class T>
  T* World::tryGet(Entity entity, Tick tick) noexcept {
    using U = std::remove_cvref_t<T>;
    static_assert(!std::is_empty_v<U>, "tryGet<Tag> is not allowed");
    OLY_ASSERT(tick <= changeTick_, "tryGet e=%u:%u type=%.*s tick=%llu above the change tick=%llu", entity.index, entity.generation,
               int(typeInfo(componentId<U>()).name.size()), typeInfo(componentId<U>()).name.data(), static_cast<unsigned long long>(tick),
               static_cast<unsigned long long>(changeTick_));

    if constexpr (std::is_const_v<T>) {
      return static_cast<const U*>(std::as_const(*this).tryGetById(entity, componentId<U>()));
    } else {
      return static_cast<U*>(tryGetById(entity, componentId<U>(), tick));
    }
  }

  template <class T>
  Tick World::changeTickOf(Entity entity) const {
    using U = std::remove_cvref_t<T>;
    static_assert(!std::is_empty_v<U>, "changeTickOf<Tag> is not allowed");
    const ComponentId componentId = oly::ecs::componentId<U>();
    uint32_t row = 0;
    const detail::Column* column = locate(entity, componentId, row);
    OLY_ASSERT(column != nullptr, "changeTickOf e=%u:%u type=%.*s", entity.index, entity.generation, int(typeInfo(componentId).name.size()),
               typeInfo(componentId).name.data());

    return column->ticks[row];
  }

  template <class T>
  std::remove_cvref_t<T>& World::insertResource(T&& value) {
    using U = std::remove_cvref_t<T>;
    const ResourceId id = resourceId<U>();
    OLY_ASSERT(resources_.find(id) == nullptr, "insertResource type=%.*s already inserted", int(resourceName(id).size()), resourceName(id).data());

    std::unique_ptr<U> owned(new U(std::forward<T>(value)));

    if (!resources_.adopt(id, owned.get(), [](void* object) noexcept { delete static_cast<U*>(object); })) {
      // Asserts off: the first resource stays, so references to it remain valid, and owned destroys the new value.
      return *static_cast<U*>(resources_.find(id));
    }

    return *owned.release();
  }

  template <class T>
  T& World::resource() {
    const ResourceId id = resourceId<T>();
    void* object = resources_.find(id);
    OLY_ASSERT(object != nullptr, "resource type=%.*s not inserted", int(resourceName(id).size()), resourceName(id).data());

    return *static_cast<T*>(object);
  }

  template <class T>
  T* World::tryResource() noexcept {
    return static_cast<T*>(resources_.find(resourceId<T>()));
  }

  template <class... Ts, class... Filters>
  Query<Ts...>& World::query(Filters... filters) {
    using Q = Query<Ts...>;
    static_assert((0 + ... + int(detail::isChanged<Filters>)) <= 1, "a query takes at most one Changed<T>");

    detail::Signature with{componentId<std::remove_const_t<Ts>>()...}, without;
    ComponentId changed = detail::NoComponent;
    (detail::addFilter(with, without, filters), ...);
    (detail::noteChanged(changed, filters), ...);
    detail::sortUnique(with);
    detail::sortUnique(without);

    QueryKey key{std::vector<uint64_t>{(uint64_t(componentId<std::remove_const_t<Ts>>()) << 1 | uint64_t(std::is_const_v<Ts>))...},
                 with, without, changed};

    if (auto it = queryCache_.find(key); it != queryCache_.end()) {
      return static_cast<Q&>(*it->second);
    }

    auto created = std::make_unique<Q>(&iterating_, &changeTick_, with, without, changed);
    created->initialize(archetypes_, smallestIndex(with));
    Q& reference = *created;
    registerQuery(std::move(key), std::move(created));
    return reference;
  }
}
