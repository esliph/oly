# Assets in C++

[Reference](../../README.md#reference) · Glossary: [Assets](../glossary.md#assets)

Headers: `oly/assets/handle.hpp` for `UntypedHandle`, `Handle<T>` and `typed`, `oly/assets/source.hpp` for `AssetSource`, `LoadState` and `staysUnderRoot`, `oly/assets/memory_source.hpp` for `MemorySource` and, on a desktop build, `oly/assets/file_source.hpp` for `FileSource`; `oly/assets/server.hpp` for `AssetServer`, `AssetServerConfig`, `AssetEvent`, `AssetEventKind` and `LiveAsset`, `oly/assets/store.hpp` for `Assets<T>`, `oly/assets/loader.hpp` for `Loader<T>` and `LoadContext`, `oly/assets/lease.hpp` for `LeaseChange`. The module knows paths, bytes, types and dependencies only. Why handles are plain values and leases explicit: [Assets](../../explanation/assets.md).

## Handles

### `UntypedHandle` and `Handle<T>`

```cpp
struct UntypedHandle {
  uint32_t slot = 0;
  uint32_t generation = 0;
  bool isNull() const noexcept;
};

template <class T>
struct Handle {
  UntypedHandle untyped;
  bool isNull() const noexcept;
};

template <class T>
Handle<T> typed(UntypedHandle untyped);
```

A handle names an asset by a slot and a generation. A generation is never 0, so `{0, 0}`, the default value, is the null handle. Both types are 8 bytes, with alignment 4, and trivially copyable, so a component may hold a `Handle<T>`. `Handle<T>` compiles while `T` is incomplete. `==` compares the slot and the generation. `typed<T>(untyped)` gives the typed handle of the same slot and generation.

### `LoadState`

```cpp
enum class LoadState : uint8_t { NotLoaded, Loading, Loaded, Failed };
```

The state of one asset. `NotLoaded` is also the state of a null or stale handle; `Loading` lasts from the `load` to the apply point that takes its result; `Failed` keeps the error until the asset is freed.

## Sources

### `AssetSource`

```cpp
class AssetSource {
 public:
  static constexpr uint64_t WholeFile = UINT64_MAX;
  virtual ~AssetSource() = default;
  virtual bool read(std::string_view path, uint64_t offset, uint64_t size, std::vector<std::byte>& bytes, std::string& error) = 0;
  virtual std::optional<uint64_t> modificationStamp(std::string_view path) = 0;
};
```

The role that gives bytes to the assets. `read` replaces `bytes` with `size` bytes from `offset` (`WholeFile` reads to the end) and returns `true`; a missing path or a range past the end returns `false` and sets `error` to a message that names the path. `modificationStamp` is a value that changes whenever the content of the path changes, and is empty when the path does not exist. Loader threads call a source, so an implementation is thread-safe.

### `staysUnderRoot`

```cpp
bool staysUnderRoot(std::string_view path) noexcept;
```

Whether the file part of `path` (before any `#`) names a file under a source's root, read lexically, without touching the disk: `false` for a path that starts with `/` or `\`, has a drive (`C:`), or has a `..` component. `FileSource` refuses such a path, and `Engine::restore` refuses a save that names one, since a path from a file must not reach outside the asset root.

### `MemorySource`

```cpp
class MemorySource final : public AssetSource {
 public:
  void write(std::string path, std::vector<std::byte> bytes);
  void remove(std::string_view path);
};
```

A source that keeps its files in memory, for a test or a game that builds its data. `write` replaces the bytes of a path and gives it a stamp that no earlier write of the source had. `remove` forgets a path. A mutex inside makes every call thread-safe.

### `FileSource`

```cpp
class FileSource final : public AssetSource {
 public:
  explicit FileSource(std::filesystem::path root);
};
```

A source that reads the files under `root`. The stamp of a path is the last write time of its file. A path that does not [stay under the root](#staysunderroot), a dependency's included, fails with `read path=<path>: the path leaves the asset root <root>` and has no stamp, so its asset reads `Failed`. It is built on the desktop; a web build does not compile it.

## Server

### `AssetServerConfig` and `AssetServer`

```cpp
struct AssetServerConfig {
  uint32_t loaderThreads = 1;
  bool deterministic = false;
  uint32_t pollMilliseconds = 250;
};

class AssetServer {
 public:
  AssetServer(ecs::World& world, AssetServerConfig config, std::function<AssetSource*()> resolveSource);
  ~AssetServer();
};
```

The server owns the loads, the leases and the loader threads of one `World`; the `World` outlives it. `resolveSource` is called once, at the first `load`, and gives the asset source every load reads through. `loaderThreads` is the number of threads that read and run the loaders; they start at the first `load`, so a server that loads nothing starts none. With 0, and on a web build, every load runs on the calling thread inside `update`. `deterministic`: see [`update`](#assetserverupdate). `pollMilliseconds` is the interval of [hot reload](#hot-reload), 0 turning it off. The destructor stops and joins the loader threads before anything else is destroyed; a load in flight is dropped.

A game does not build one: the `Engine` owns a server, configured by the `asset` fields of `EngineConfig`, whose `resolveSource` resolves the `assets::AssetSource` service, and runs its apply point once per fixed step and its `applyLeases` at each phase's flush. Systems reach it as `Res<AssetServer>` and `Res<const AssetServer>`, and stage leases through `Commands::acquire` and `release` ([`Engine::assets`](engine-and-systems.md#engineassets)).

### `AssetServer::registerLoader`

```cpp
template <class T>
void registerLoader(std::string_view extension, Loader<T> loader);
```

Makes `loader` the loader of the paths whose file part ends with `extension`, dot included (`".png"`), for the asset type `T`. `T` has a `core::Identity` (the asset type of the schema) and is default constructible. The first registration of `T` inserts `Assets<T>` into the `World`. An extension registered twice, an extension without its leading dot and a registration after the first `load` stop with `OLY_ASSERT`.

### `AssetServer::load`

```cpp
template <class T>
Handle<T> load(std::string_view path);
```

Returns the handle of `path` at once. A path already known returns its handle and starts nothing; a new path takes the lowest free slot and queues the load. Either way the call stages one owner lease (`+1`), applied at the next [`applyLeases`](#leasechange-and-assetserverapplyleases), so each `load` is matched by one `release`. A path may carry a label after `#` (`regions/r.0.0.region#12.7`): the extension of the part before `#` picks the loader. A path with no loader for its extension and `T`, a known path loaded as another type and a first `load` whose `resolveSource` returns `nullptr` stop with `OLY_ASSERT` naming the path and the type.

### `AssetServer::acquire` and `AssetServer::release`

```cpp
void acquire(UntypedHandle handle);
void release(UntypedHandle handle);
```

Stage `+1` and `-1` on the owner lease count, for code outside systems. A stale or null handle stops with `OLY_ASSERT` naming the handle as `slot:generation`.

### `LeaseChange` and `AssetServer::applyLeases`

```cpp
struct LeaseChange {
  UntypedHandle handle;
  int32_t delta = 0;
};

void applyLeases(std::span<const LeaseChange> changes);
```

Applies the staged changes and then `changes`, every `+1` before every `-1`, so a batch that is valid in some order is valid in any order. A count below 0 after the batch stops with `OLY_ASSERT` (`applyLeases handle=<slot>:<generation> path=<path> type=<type>: release below 0`); a stale handle stops too. An asset whose count reaches 0 is freed at the next `update`, not here.

### `AssetServer::update`

```cpp
void update();
```

The apply point, the only writer of `Assets<T>` outside systems. In order: it applies the staged leases, clears `events()`, queues the [reloads](#hot-reload) of the files a poll found changed, takes the finished loads and reloads, and frees every asset left with no lease. A finished load enters `Assets<T>` and becomes `Loaded`, or `Failed` with its error, with an event either way; a result whose asset was freed, or that holds no lease any more, is destroyed. Freeing destroys the data, bumps the slot's generation (never 0) and frees the slot, so every handle to it becomes stale. Results are taken in the order of their `load`. In deterministic mode `update` first waits until every load requested before the call has a result, and every reload it has just queued, so the same calls give the same states at every apply point, whatever the threads' speed; otherwise it takes what has finished.

### `AssetServer::waitForLoads`

```cpp
void waitForLoads();
```

Runs apply points that wait for every load requested, as deterministic mode does, until `loadsInFlight()` is 0: the dependencies an apply point starts are waited for too. `Engine::restore` calls it after the loads of a save; a tool or a test calls it to have every load taken now.

### `LiveAsset`, `AssetServer::liveAssets` and `AssetServer::restoreAsset`

```cpp
struct LiveAsset {
  UntypedHandle handle;
  core::StableId type = core::NoStableId;
  std::string_view path;
  uint32_t ownerLeases = 0;
};

std::vector<LiveAsset> liveAssets() const;
UntypedHandle restoreAsset(core::StableId type, std::string_view path, uint32_t ownerLeases, std::string& error);
```

What `Engine::save` and `Engine::restore` use to keep the assets in a save ([Save and restore](../../how-to/save-and-restore.md#6-keep-asset-handles-in-saved-data)). `liveAssets` lists the slots in use in slot order, with the stable id of their asset type and their owner leases, the staged changes counted; the leases that parents hold are not listed, since a parent's load takes them again. An asset that no lease holds any more is left out. `path` is valid until the next apply point.

`restoreAsset` loads `path` as the asset type whose stable id is `type`, like a `load` (a known path keeps its handle), and adds `ownerLeases` to its owner count at once rather than at the next apply point. An asset restored with no owner lease is freed at the end of the next apply point unless a parent's load names it before, which is how a dependency comes back shared. It returns the null handle and changes nothing, with no `OLY_ASSERT`, setting `error` to the cause: `this build has no loader for its asset type`, `this build has no loader for the extension "<extension>" and the asset type <type>`, `the path is loaded as the asset type <type>`, or `its owner leases would pass UINT32_MAX (<held> held, <saved> saved)`. A first load with no asset source stops with `OLY_ASSERT`, as `load` does.

### Queries

```cpp
LoadState state(UntypedHandle handle) const;
LoadState stateWithDependencies(UntypedHandle handle) const;
std::string_view path(UntypedHandle handle) const;
std::string_view error(UntypedHandle handle) const;
uint32_t leaseCount(UntypedHandle handle) const;
uint32_t liveAssetCount() const noexcept;
uint64_t loadsInFlight() const noexcept;
std::span<const AssetEvent> events() const noexcept;
```

A stale or null handle reads `NotLoaded`, an empty path and error, and 0 leases. `state` is the asset's own state: a parent is `Loaded` at the apply point that takes its own result, whatever its dependencies. `stateWithDependencies` walks the asset and its [dependencies](#dependencies), taken recursively: `Failed` if one of them failed or names a dependency that could not load, then `Loading` if one is loading, else `Loaded`; a cycle reads as its members' own states, and the walk returns. `leaseCount` counts owner and dependency leases. `liveAssetCount` counts the slots in use, loaded or not. `loadsInFlight` counts the loads requested whose result no apply point has taken yet, dropped ones included. `events()` holds the events of the last apply point until the next.

### `AssetEvent` and `AssetEventKind`

```cpp
enum class AssetEventKind : uint8_t { Loaded, Failed, Modified, DependencyModified };

struct AssetEvent {
  UntypedHandle handle;
  AssetEventKind kind = AssetEventKind::Loaded;
};
```

`Loaded` and `Failed` report a load that finished at the apply point; `Failed` also reports a loaded parent with a dependency that could not load, and a reload that failed. `Modified` reports an asset whose data a [reload](#hot-reload) replaced, and `DependencyModified` each live parent that holds a dependency lease on it (its direct parents only).

## Stores and loaders

### `Assets<T>`

```cpp
template <class T>
class Assets {
 public:
  const T* get(Handle<T> handle) const noexcept;
  T* get(Handle<T> handle) noexcept;
};
```

The loaded assets of type `T`, a `World` resource that `registerLoader` inserts; a system reads it as `Res<const Assets<T>>`. `get` returns `nullptr` unless the asset is `Loaded` and the handle's generation is the slot's, so a stale handle never reads the asset that reuses its slot. A pointer is valid until the next apply point. `Assets<T>` has no stable id: it is not hashed or saved.

### `Loader<T>` and `LoadContext`

```cpp
template <class T>
using Loader = bool (*)(LoadContext& context, T& asset);

class LoadContext {
 public:
  LoadContext(AssetSource& source, std::string_view path);
  std::string_view path() const noexcept;
  std::string_view label() const noexcept;
  const std::string& error() const noexcept;
  bool read(uint64_t offset, uint64_t size, std::vector<std::byte>& bytes);
  bool readAll(std::vector<std::byte>& bytes);
  template <class D>
  uint32_t dependOn(std::string_view path);
  void fail(std::string message);
};
```

A loader fills a default-constructed `T` and returns `true`, or returns `false` to fail. It runs on a loader thread, so it touches only `context` and `asset`. `path()` is the whole path, `label()` the part after `#` (empty without one). `read` and `readAll` read the file part through the source; a failed read sets `error()` to the source's message, which becomes the load's error when the loader returns `false`. `fail(message)` sets the error instead. A loader that returns `false` with no error fails with a message that says so. A loader must not throw: it reports every failure through its return value. `dependOn<D>(path)` names a dependency of type `D` and returns its index, from 0 in call order; see [Dependencies](#dependencies). A test can build a `LoadContext` over a `MemorySource` to run a loader alone.

## Dependencies

### `AssetServer::dependency`

```cpp
template <class D, class T>
Handle<D> dependency(Handle<T> parent, uint32_t index) const;
```

A loader names what its asset depends on with `context.dependOn<D>(path)`; it never gets a handle on the loader thread. The apply point that takes a successful load turns its dependency paths into loads, in (parent slot, index) order, so the slots they get depend only on which results that apply point takes, never on the threads. Each one is a *dependency lease* on the dependency, held by the parent: a path already known returns its handle and adds the lease, so two parents of one dependency share its handle and give it 2 leases, and a dependency the game also loaded keeps its owner lease. A failed load requests none of its dependencies. A result whose owner released it in the step of its load is still placed when a parent taken at the same apply point names its path, so the dependency does not stay `Loading`. Freeing a parent drops its dependency leases at the same apply point, so releasing the head of a chain frees the whole chain, except a dependency someone else still holds. A cycle holds itself: its members are never freed.

A dependency path comes from a data file, so a bad one does not stop the engine: a path with no loader for its extension and `D`, or a path already loaded as another type, takes no slot. The parent stays `Loaded` in `state`, its `stateWithDependencies` is `Failed`, the apply point sends a `Failed` event for the parent, and `error(parent)` names it (`dependOn path=<path> type=<D> from "<parent path>": no loader for the extension ".bin" and this type`, or `...: the path is loaded as type <type>`; several are joined by `; `).

`dependency<D>(parent, index)` returns the handle of the parent's dependency `index`, the value `dependOn` returned. The dependencies exist from the apply point that loads the parent. A dependency that could not load is the null handle. A stale parent, an index the parent does not have (also before it is loaded) and a dependency that is not a `D` stop with `OLY_ASSERT` naming the parent as `slot:generation`, the index and the type. In deterministic mode the dependencies an apply point requests are waited for by the next one, not by itself.

## Hot reload

### `AssetServer::pollNow`

```cpp
void pollNow();
```

Runs one poll pass now, on the calling thread, instead of waiting for `pollMilliseconds`: for tests and tools. It works with any `pollMilliseconds`, 0 included. A change it finds reloads from the next `update`.

### What reloads

The server watches the file part of every loaded asset (`regions/r.0.0.region` for `regions/r.0.0.region#12.7`) by its stamp (`AssetSource::modificationStamp`), read on the loader thread before the bytes of the load. Every `pollMilliseconds` the first loader thread, or `update` itself with 0 loader threads, compares the stamps of a copy of the watched files with the source's; it touches nothing else of the server. A changed stamp reloads, at the next apply point, every asset whose file part is that file, through the same loader: all the labels of one region file reload together. A label whose first load read another version of the file than its watched labels reloads from the apply point that takes it, so a write during that load is not missed. A file that disappears changes its stamp too, so its assets reload and fail.

At the apply point that takes a reload, the new data replaces the old behind the same handle: same slot, same generation, state `Loaded`, and a `Modified` event. A pointer into `Assets<T>` taken before that apply point is invalid after it. The reloaded asset's dependencies are the ones its loader names this time: new ones load in (parent slot, index) order, one named again keeps its handle and its single lease, and one no longer named loses the lease and is freed if nothing else holds it; `dependency(parent, index)` follows the new list. Each live parent of the reloaded asset gets `DependencyModified`; whether it reloads itself is its loader's business, and it does not reload on its own.

A reload whose loader fails keeps the old data behind the handle and the state `Loaded`, sends a `Failed` event and sets `error(handle)`; the next write that loads clears the error and reloads. A reload of an asset released before the result arrives is dropped, and does not bring the asset back. A freed asset's file is no longer polled once no live asset reads it. An asset whose first load failed is not watched.

Hot reload is for development: a game that ships sets `assetPollMilliseconds` to 0. A web build has no loader threads, so it never polls on its own ([Limits](../limits.md#the-web)).
