#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <queue>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "oly/assets/handle.hpp"
#include "oly/assets/lease.hpp"
#include "oly/assets/loader.hpp"
#include "oly/assets/source.hpp"
#include "oly/assets/store.hpp"
#include "oly/core/identity.hpp"
#include "oly/core/stable_id.hpp"
#include "oly/ecs/world.hpp"

namespace oly::assets {
  struct AssetServerConfig {
    uint32_t loaderThreads = 1;
    bool deterministic = false;
    uint32_t pollMilliseconds = 250;
  };

  // Modified and DependencyModified come from hot reload.
  enum class AssetEventKind : uint8_t { Loaded,
                                        Failed,
                                        Modified,
                                        DependencyModified };

  struct AssetEvent {
    UntypedHandle handle;
    AssetEventKind kind = AssetEventKind::Loaded;
  };

  // What a save keeps of a live asset: the leases its owners hold, not those its parents hold, which the parents' loads take
  // again.
  struct LiveAsset {
    UntypedHandle handle;
    core::StableId type = core::NoStableId;
    std::string_view path;
    uint32_t ownerLeases = 0;
  };

  namespace detail {
    class LoaderThreads;
    struct FileStamp;

    // What a loader thread needs to run the loader of one type without knowing the type.
    struct LoadJob {
      std::expected<void, std::string> (*run)(void (*loader)(), LoadContext& context, void* asset) = nullptr;
      void (*loader)() = nullptr;
      void* (*create)() = nullptr;
      void (*destroy)(void* asset) noexcept = nullptr;
    };
  }

  class AssetServer {
   private:
    struct AssetType {
      std::string_view name;
      core::StableId stableId = core::NoStableId;
      void* store = nullptr;
      void (*place)(void* store, UntypedHandle handle, void* asset) = nullptr;
      void (*erase)(void* store, uint32_t slot) noexcept = nullptr;
    };

    struct LoaderEntry {
      std::string extension;
      uint32_t typeIndex = 0;
      detail::LoadJob job;
    };

    struct Slot {
      std::string path;
      std::string error;
      // Each one holds a dependency lease, dropped when this slot is freed; null for a path that could not load.
      std::vector<UntypedHandle> dependencies;
      uint32_t generation = 1;
      uint32_t ownerCount = 0;
      uint32_t dependencyCount = 0;
      uint32_t typeIndex = 0;
      LoadState state = LoadState::NotLoaded;
      bool live = false;
      // Counted in watchedFiles_, from its first successful load until it is freed.
      bool watched = false;
    };

    struct WatchedFile {
      std::optional<uint64_t> stamp;
      uint32_t slotCount = 0;
    };

    struct PathHash {
      using is_transparent = void;

      size_t operator()(std::string_view path) const noexcept {
        return std::hash<std::string_view>{}(path);
      }
    };

    ecs::World& world_;
    AssetServerConfig config_;
    std::function<AssetSource*()> resolveSource_;
    AssetSource* source_ = nullptr;
    std::vector<AssetType> types_;
    std::vector<LoaderEntry> loaders_;
    std::vector<Slot> slots_;
    std::priority_queue<uint32_t, std::vector<uint32_t>, std::greater<>> freeSlots_;
    std::unordered_map<std::string, uint32_t, PathHash, std::equal_to<>> slotOfPath_;
    std::vector<LeaseChange> stagedLeases_;
    std::vector<uint32_t> unleasedSlots_;
    std::vector<AssetEvent> events_;
    // By file part: the labels of one file share its stamp.
    std::unordered_map<std::string, WatchedFile, PathHash, std::equal_to<>> watchedFiles_;
    bool watchedFilesChanged_ = false;
    uint32_t liveCount_ = 0;
    uint64_t requestedLoads_ = 0;
    uint64_t receivedLoads_ = 0;
    // Declared last, so the loader threads are joined before anything they touch is destroyed.
    std::unique_ptr<detail::LoaderThreads> loaderThreads_;

   public:
    // `resolveSource` is called once, at the first load; the World outlives the server.
    AssetServer(ecs::World& world, AssetServerConfig config, std::function<AssetSource*()> resolveSource);
    AssetServer(const AssetServer&) = delete;
    AssetServer& operator=(const AssetServer&) = delete;
    ~AssetServer();

    // Inserts Assets<T> into the World. `extension` includes its dot (".png").
    template <class T>
    void registerLoader(std::string_view extension, Loader<T> loader);

    // A known path returns its handle. Either way the load stages one owner lease.
    template <class T>
    Handle<T> load(std::string_view path) {
      static_assert(core::HasIdentity<T>, "load: an asset type needs a core::Identity");
      return typed<T>(loadUntyped(path, core::Identity<T>::qualifiedName));
    }

    // The handle of the dependency a loader named with LoadContext::dependOn, once the parent is loaded; null when
    // that path could not load (no loader, or loaded as another type: see error(parent)).
    template <class D, class T>
    Handle<D> dependency(Handle<T> parent, uint32_t index) const {
      static_assert(core::HasIdentity<D>, "dependency: an asset type needs a core::Identity");
      return typed<D>(dependencyUntyped(parent.untyped, index, core::Identity<D>::qualifiedName));
    }

    void acquire(UntypedHandle handle);
    void release(UntypedHandle handle);

    // Applies the staged leases, then `changes`: every +1 before every -1.
    void applyLeases(std::span<const LeaseChange> changes);

    // The apply point.
    void update();

    // Blocks until no load is in flight, the dependencies those loads name included, taking each result at an apply point.
    void waitForLoads();

    // In slot order. The owner leases count the staged changes too; an asset that no lease holds any more is left out.
    std::vector<LiveAsset> liveAssets() const;

    // A save's asset: loads `path` as the asset type `type` (a known path keeps its handle) and gives it `ownerLeases` at
    // once, so an asset only a parent holds waits, unfreed, for that parent's load to name it. An error, with nothing
    // changed, when this build has no loader for the type or for the path's extension, the path is loaded as another type,
    // or the owner leases would pass UINT32_MAX.
    std::expected<UntypedHandle, std::string> restoreAsset(core::StableId type, std::string_view path, uint32_t ownerLeases);

    // One poll pass now, on the calling thread, instead of waiting for the interval (tests and tools). A changed file
    // reloads from the next update; in deterministic mode that update waits for the reload.
    void pollNow();

    LoadState state(UntypedHandle handle) const;
    LoadState stateWithDependencies(UntypedHandle handle) const;
    std::string_view path(UntypedHandle handle) const;
    std::string_view error(UntypedHandle handle) const;
    uint32_t leaseCount(UntypedHandle handle) const;
    uint32_t liveAssetCount() const noexcept {
      return liveCount_;
    }

    // Requested loads whose result an apply point has not taken yet, dropped ones included.
    uint64_t loadsInFlight() const noexcept {
      return requestedLoads_ - receivedLoads_;
    }

    // The events of the last apply point.
    std::span<const AssetEvent> events() const noexcept {
      return events_;
    }

   private:
    void addLoader(std::string_view extension, const AssetType& type, const detail::LoadJob& job);
    void resolveSource(const char* operation, std::string_view path, std::string_view typeName);
    void applyPoint(bool waitForEveryLoad);
    UntypedHandle loadUntyped(std::string_view path, std::string_view typeName);
    // The null handle when the path is not live.
    UntypedHandle knownHandle(std::string_view path) const;
    const LoaderEntry* findLoader(std::string_view path, std::string_view typeName) const;
    // A new slot with its load queued; no lease.
    UntypedHandle startLoad(std::string_view path, const LoaderEntry& loader);
    void loadDependencies(uint32_t parentSlot, std::span<const detail::DependencyRequest> requests);
    UntypedHandle dependencyUntyped(UntypedHandle parent, uint32_t index, std::string_view typeName) const;
    bool isCurrent(UntypedHandle handle) const noexcept;
    void stage(UntypedHandle handle, int32_t delta);
    void applyLeaseChange(const LeaseChange& change);
    void queueReloads(const std::vector<detail::FileStamp>& changedFiles);
    void queueReload(uint32_t slotIndex);
    void watchFile(uint32_t slotIndex, std::optional<uint64_t> stamp);
    void unwatchFile(Slot& slot);
    // Drops the slot's dependency leases and empties its list; a dependency left with no lease is freed at the end of
    // the apply point unless something leases it again before.
    void releaseDependencies(Slot& slot);
    void sendDependencyModified(UntypedHandle dependency);
    void publishWatchedFiles();
    void freeUnleasedSlots();

    template <class T>
    static void placeAsset(void* store, UntypedHandle handle, void* asset) {
      static_cast<Assets<T>*>(store)->place(handle, std::unique_ptr<T>(static_cast<T*>(asset)));
    }

    template <class T>
    static void eraseAsset(void* store, uint32_t slot) noexcept {
      static_cast<Assets<T>*>(store)->erase(slot);
    }

    template <class T>
    static void* createAsset() {
      return new T();
    }

    template <class T>
    static void destroyAsset(void* asset) noexcept {
      delete static_cast<T*>(asset);
    }

    template <class T>
    static std::expected<void, std::string> runLoader(void (*loader)(), LoadContext& context, void* asset) {
      return reinterpret_cast<Loader<T>>(loader)(context, *static_cast<T*>(asset));
    }
  };

  template <class T>
  void AssetServer::registerLoader(std::string_view extension, Loader<T> loader) {
    static_assert(core::HasIdentity<T>, "registerLoader: an asset type needs a core::Identity");
    static_assert(std::is_default_constructible_v<T>, "registerLoader: an asset type is default constructible");

    Assets<T>* store = world_.tryResource<Assets<T>>();
    if (store == nullptr) {
      store = &world_.insertResource(Assets<T>{});
    }

    const std::string_view name = core::Identity<T>::qualifiedName;
    const AssetType type{name, core::stableIdOf(name), store, &placeAsset<T>, &eraseAsset<T>};
    const detail::LoadJob job{&runLoader<T>, reinterpret_cast<void (*)()>(loader), &createAsset<T>, &destroyAsset<T>};
    addLoader(extension, type, job);
  }
}
