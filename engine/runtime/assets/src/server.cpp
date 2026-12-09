#include "oly/assets/server.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "loader_threads.hpp"
#include "oly/core/assert.hpp"

namespace oly::assets {
  namespace {
    std::string_view filePartOf(std::string_view path) {
      return path.substr(0, path.find('#'));
    }

    std::string_view extensionOf(std::string_view path) {
      const std::string_view filePart = filePartOf(path);
      const size_t nameStart = filePart.find_last_of('/');
      const size_t dot = filePart.find_last_of('.');
      if (dot == std::string_view::npos || (nameStart != std::string_view::npos && dot < nameStart)) {
        return {};
      }
      return filePart.substr(dot);
    }

    uint32_t nextGeneration(uint32_t generation) {
      return generation == UINT32_MAX ? 1 : generation + 1;
    }
  }

  AssetServer::AssetServer(ecs::World& world, AssetServerConfig config, std::function<AssetSource*()> resolveSource)
    : world_(world),
      config_(config),
      resolveSource_(std::move(resolveSource)) {}

  AssetServer::~AssetServer() {
    loaderThreads_.reset();
  }

  void AssetServer::addLoader(std::string_view extension, const AssetType& type, const detail::LoadJob& job) {
    OLY_ASSERT(loaderThreads_ == nullptr, "registerLoader extension=%.*s type=%.*s: registered after the first load", int(extension.size()), extension.data(), int(type.name.size()), type.name.data());
    OLY_ASSERT(!extension.empty() && extension.front() == '.', "registerLoader extension=%.*s type=%.*s: an extension starts with a dot", int(extension.size()), extension.data(), int(type.name.size()), type.name.data());
    for (const LoaderEntry& entry : loaders_) {
      if (entry.extension == extension) {
        OLY_ASSERT(false, "registerLoader extension=%.*s type=%.*s: the extension is already registered for type %.*s", int(extension.size()), extension.data(), int(type.name.size()), type.name.data(), int(types_[entry.typeIndex].name.size()), types_[entry.typeIndex].name.data());
      }
    }

    const auto knownType = std::find_if(types_.begin(), types_.end(), [&](const AssetType& candidate) { return candidate.stableId == type.stableId; });
    const uint32_t typeIndex = static_cast<uint32_t>(knownType - types_.begin());
    if (knownType == types_.end()) {
      types_.push_back(type);
    }
    loaders_.push_back(LoaderEntry{std::string(extension), typeIndex, job});
  }

  UntypedHandle AssetServer::loadUntyped(std::string_view path, std::string_view typeName) {
    UntypedHandle handle = knownHandle(path);
    if (handle.isNull()) {
      const LoaderEntry* loader = findLoader(path, typeName);
      OLY_ASSERT(loader != nullptr, "load path=%.*s type=%.*s: no loader for the extension \"%.*s\" and this type", int(path.size()), path.data(), int(typeName.size()), typeName.data(), int(extensionOf(path).size()), extensionOf(path).data());
      if (loader == nullptr) {
        return {};
      }

      resolveSource("load", path, typeName);
      handle = startLoad(path, *loader);
    } else {
      [[maybe_unused]] const std::string_view loadedName = types_[slots_[handle.slot].typeIndex].name;
      OLY_ASSERT(loadedName == typeName, "load path=%.*s type=%.*s: the path is loaded as type %.*s", int(path.size()), path.data(), int(typeName.size()), typeName.data(), int(loadedName.size()), loadedName.data());
    }

    stagedLeases_.push_back(LeaseChange{handle, +1});
    return handle;
  }

  void AssetServer::resolveSource([[maybe_unused]] const char* operation, [[maybe_unused]] std::string_view path, [[maybe_unused]] std::string_view typeName) {
    if (source_ == nullptr) {
      source_ = resolveSource_ ? resolveSource_() : nullptr;
      OLY_ASSERT(source_ != nullptr, "%s path=%.*s type=%.*s: no asset source", operation, int(path.size()), path.data(), int(typeName.size()), typeName.data());
    }
  }

  UntypedHandle AssetServer::restoreAsset(core::StableId type, std::string_view path, uint32_t ownerLeases, std::string& error) {
    const auto knownType = std::find_if(types_.begin(), types_.end(), [type](const AssetType& candidate) { return candidate.stableId == type; });

    if (knownType == types_.end()) {
      error = "this build has no loader for its asset type";
      return {};
    }

    const std::string_view typeName = knownType->name;
    UntypedHandle handle = knownHandle(path);

    if (handle.isNull()) {
      const LoaderEntry* loader = findLoader(path, typeName);

      if (loader == nullptr) {
        error = "this build has no loader for the extension \"" + std::string(extensionOf(path)) + "\" and the asset type " + std::string(typeName);
        return {};
      }

      resolveSource("restoreAsset", path, typeName);
      handle = startLoad(path, *loader);
    } else if (types_[slots_[handle.slot].typeIndex].stableId != type) {
      error = "the path is loaded as the asset type " + std::string(types_[slots_[handle.slot].typeIndex].name);
      return {};
    } else if (ownerLeases > UINT32_MAX - slots_[handle.slot].ownerCount) {
      error = "its owner leases would pass UINT32_MAX (" + std::to_string(slots_[handle.slot].ownerCount) + " held, " + std::to_string(ownerLeases) + " saved)";
      return {};
    }

    Slot& slot = slots_[handle.slot];
    slot.ownerCount += ownerLeases;

    if (slot.ownerCount == 0 && slot.dependencyCount == 0) {
      unleasedSlots_.push_back(handle.slot);
    }

    return handle;
  }

  std::vector<LiveAsset> AssetServer::liveAssets() const {
    std::vector<int64_t> ownerLeases(slots_.size(), 0);

    for (uint32_t slotIndex = 0; slotIndex < slots_.size(); ++slotIndex) {
      ownerLeases[slotIndex] = slots_[slotIndex].ownerCount;
    }

    for (const LeaseChange& change : stagedLeases_) {
      ownerLeases[change.handle.slot] += change.delta;
    }

    std::vector<LiveAsset> assets;

    for (uint32_t slotIndex = 0; slotIndex < slots_.size(); ++slotIndex) {
      const Slot& slot = slots_[slotIndex];

      if (!slot.live || ownerLeases[slotIndex] + slot.dependencyCount <= 0) {
        continue;
      }

      const uint32_t leases = static_cast<uint32_t>(std::max<int64_t>(ownerLeases[slotIndex], 0));
      assets.push_back(LiveAsset{UntypedHandle{slotIndex, slot.generation}, types_[slot.typeIndex].stableId, slot.path, leases});
    }

    return assets;
  }

  UntypedHandle AssetServer::knownHandle(std::string_view path) const {
    const auto known = slotOfPath_.find(path);
    return known == slotOfPath_.end() ? UntypedHandle{} : UntypedHandle{known->second, slots_[known->second].generation};
  }

  const AssetServer::LoaderEntry* AssetServer::findLoader(std::string_view path, std::string_view typeName) const {
    const std::string_view extension = extensionOf(path);
    const auto loader = std::find_if(loaders_.begin(), loaders_.end(), [&](const LoaderEntry& entry) { return entry.extension == extension && types_[entry.typeIndex].name == typeName; });
    return loader == loaders_.end() ? nullptr : &*loader;
  }

  UntypedHandle AssetServer::startLoad(std::string_view path, const LoaderEntry& loader) {
    if (loaderThreads_ == nullptr) {
      loaderThreads_ = std::make_unique<detail::LoaderThreads>(config_.loaderThreads, config_.pollMilliseconds, *source_);
    }

    uint32_t slotIndex = static_cast<uint32_t>(slots_.size());
    if (freeSlots_.empty()) {
      slots_.emplace_back();
    } else {
      slotIndex = freeSlots_.top();
      freeSlots_.pop();
    }
    Slot& slot = slots_[slotIndex];
    slot.path = std::string(path);
    slot.typeIndex = loader.typeIndex;
    slot.state = LoadState::Loading;
    slot.live = true;
    slotOfPath_.emplace(slot.path, slotIndex);
    ++liveCount_;

    const UntypedHandle handle{slotIndex, slot.generation};
    loaderThreads_->submit(detail::LoadRequest{requestedLoads_++, handle, slot.path, loader.job});
    return handle;
  }

  void AssetServer::loadDependencies(uint32_t parentSlot, std::span<const detail::DependencyRequest> requests) {
    bool anyFailed = false;
    for (const detail::DependencyRequest& request : requests) {
      // A dependency path comes from a data file, so a bad one fails the parent's dependencies instead of asserting.
      std::string problem;
      UntypedHandle handle = knownHandle(request.path);
      if (handle.isNull()) {
        const LoaderEntry* loader = findLoader(request.path, request.typeName);
        if (loader == nullptr) {
          problem = "no loader for the extension \"" + std::string(extensionOf(request.path)) + "\" and this type";
        } else {
          handle = startLoad(request.path, *loader);
        }
      } else {
        const std::string_view loadedName = types_[slots_[handle.slot].typeIndex].name;
        if (loadedName != request.typeName) {
          problem = "the path is loaded as type " + std::string(loadedName);
          handle = {};
        }
      }

      // startLoad may grow slots_, so no reference into it is held across the call.
      Slot& parent = slots_[parentSlot];
      if (problem.empty()) {
        ++slots_[handle.slot].dependencyCount;
      } else {
        parent.error += (parent.error.empty() ? "" : "; ") + ("dependOn path=" + request.path + " type=" + std::string(request.typeName) + " from \"" + parent.path + "\": " + problem);
        anyFailed = true;
      }
      parent.dependencies.push_back(handle);
    }

    if (anyFailed) {
      events_.push_back(AssetEvent{UntypedHandle{parentSlot, slots_[parentSlot].generation}, AssetEventKind::Failed});
    }
  }

  UntypedHandle AssetServer::dependencyUntyped(UntypedHandle parent, uint32_t index, [[maybe_unused]] std::string_view typeName) const {
    OLY_ASSERT(isCurrent(parent), "dependency handle=%u:%u index=%u type=%.*s: stale parent handle", parent.slot, parent.generation, index, int(typeName.size()), typeName.data());
    const Slot& slot = slots_[parent.slot];
    OLY_ASSERT(index < slot.dependencies.size(), "dependency handle=%u:%u path=%s index=%u type=%.*s: the parent has %zu dependencies (they exist once it is loaded)", parent.slot, parent.generation, slot.path.c_str(), index, int(typeName.size()), typeName.data(), slot.dependencies.size());
    const UntypedHandle handle = slot.dependencies[index];
    if (handle.isNull()) {
      return handle;
    }
    [[maybe_unused]] const std::string_view dependencyName = types_[slots_[handle.slot].typeIndex].name;
    OLY_ASSERT(dependencyName == typeName, "dependency handle=%u:%u path=%s index=%u type=%.*s: the dependency %s is of type %.*s", parent.slot, parent.generation, slot.path.c_str(), index, int(typeName.size()), typeName.data(), slots_[handle.slot].path.c_str(), int(dependencyName.size()), dependencyName.data());
    return handle;
  }

  bool AssetServer::isCurrent(UntypedHandle handle) const noexcept {
    return handle.slot < slots_.size() && slots_[handle.slot].live && slots_[handle.slot].generation == handle.generation;
  }

  void AssetServer::stage(UntypedHandle handle, int32_t delta) {
    OLY_ASSERT(isCurrent(handle), "%s handle=%u:%u: stale handle, its asset was freed", delta > 0 ? "acquire" : "release", handle.slot, handle.generation);
    stagedLeases_.push_back(LeaseChange{handle, delta});
  }

  void AssetServer::acquire(UntypedHandle handle) {
    stage(handle, +1);
  }

  void AssetServer::release(UntypedHandle handle) {
    stage(handle, -1);
  }

  void AssetServer::applyLeases(std::span<const LeaseChange> changes) {
    // Counts are sums: applying every +1 first keeps a valid batch above 0 in any order inside it.
    const auto applyWhere = [&](auto isPicked) {
      for (const LeaseChange& change : stagedLeases_) {
        if (isPicked(change.delta)) {
          applyLeaseChange(change);
        }
      }
      for (const LeaseChange& change : changes) {
        if (isPicked(change.delta)) {
          applyLeaseChange(change);
        }
      }
    };
    applyWhere([](int32_t delta) { return delta > 0; });
    applyWhere([](int32_t delta) { return delta < 0; });

    stagedLeases_.clear();
  }

  void AssetServer::applyLeaseChange(const LeaseChange& change) {
    const UntypedHandle handle = change.handle;
    OLY_ASSERT(isCurrent(handle), "applyLeases handle=%u:%u delta=%d: stale handle, its asset was freed", handle.slot, handle.generation, change.delta);
    if (!isCurrent(handle)) {
      return;
    }

    Slot& slot = slots_[handle.slot];
    const int64_t count = int64_t(slot.ownerCount) + change.delta;
    OLY_ASSERT(count >= 0, "applyLeases handle=%u:%u path=%s type=%.*s: release below 0 (count %u, delta %d)", handle.slot, handle.generation, slot.path.c_str(), int(types_[slot.typeIndex].name.size()), types_[slot.typeIndex].name.data(), slot.ownerCount, change.delta);

    if (count < 0) {
      return;
    }

    slot.ownerCount = static_cast<uint32_t>(count);
    if (slot.ownerCount == 0 && slot.dependencyCount == 0) {
      unleasedSlots_.push_back(handle.slot);
    }
  }

  void AssetServer::update() {
    applyPoint(config_.deterministic);
  }

  void AssetServer::waitForLoads() {
    // Each apply point may start the loads of the dependencies it takes.
    do {
      applyPoint(true);
    } while (loadsInFlight() != 0);
  }

  void AssetServer::applyPoint(bool waitForEveryLoad) {
    applyLeases({});
    events_.clear();

    if (loaderThreads_ != nullptr) {
      // Queued before collect, so deterministic mode waits for a reload found by a poll before this apply point.
      queueReloads(loaderThreads_->takeChangedFiles());
      std::vector<detail::LoadResult> results = loaderThreads_->collect(waitForEveryLoad);
      // Threads finish in any order; the request order keeps the events the same in every run.
      std::sort(results.begin(), results.end(), [](const detail::LoadResult& left, const detail::LoadResult& right) { return left.sequence < right.sequence; });
      receivedLoads_ += results.size();
      std::vector<std::pair<uint32_t, const std::vector<detail::DependencyRequest>*>> parents;

      const auto take = [&](detail::LoadResult& result) {
        Slot& slot = slots_[result.handle.slot];
        if (!result.succeeded) {
          // A reload that fails keeps the data of the last good load behind the handle.
          if (!result.reload) {
            slot.state = LoadState::Failed;
          }
          slot.error = std::move(result.error);
          events_.push_back(AssetEvent{result.handle, AssetEventKind::Failed});
          return;
        }

        const AssetType& type = types_[slot.typeIndex];
        type.place(type.store, result.handle, result.asset.release());
        if (result.reload) {
          slot.error.clear();
          // The new load names its dependencies again: the list is replaced, not appended to.
          releaseDependencies(slot);
          events_.push_back(AssetEvent{result.handle, AssetEventKind::Modified});
          sendDependencyModified(result.handle);
        } else {
          slot.state = LoadState::Loaded;
          watchFile(result.handle.slot, result.stamp);
          events_.push_back(AssetEvent{result.handle, AssetEventKind::Loaded});
        }
        if (!result.dependencies.empty()) {
          parents.emplace_back(result.handle.slot, &result.dependencies);
        }
      };

      // A result with no lease left waits: a parent taken at this apply point may name its path again.
      std::vector<detail::LoadResult*> unleased;
      for (detail::LoadResult& result : results) {
        // A result whose asset was released, or whose slot was reused, is destroyed with `results`.
        if (!isCurrent(result.handle)) {
          continue;
        }
        const Slot& slot = slots_[result.handle.slot];
        if (slot.ownerCount == 0 && slot.dependencyCount == 0) {
          unleased.push_back(&result);
        } else {
          take(result);
        }
      }

      while (!parents.empty()) {
        // Slots are given in (parent slot, index) order, so they depend only on which results this apply point takes.
        std::sort(parents.begin(), parents.end(), [](const auto& left, const auto& right) { return left.first < right.first; });
        const auto round = std::exchange(parents, {});
        for (const auto& [parentSlot, requests] : round) {
          loadDependencies(parentSlot, *requests);
        }

        for (detail::LoadResult*& result : unleased) {
          if (result != nullptr && slots_[result->handle.slot].dependencyCount > 0) {
            take(*result);
            result = nullptr;
          }
        }
      }
    }

    freeUnleasedSlots();
    publishWatchedFiles();
  }

  void AssetServer::pollNow() {
    if (loaderThreads_ != nullptr) {
      loaderThreads_->pollNow();
    }
  }

  void AssetServer::queueReloads(const std::vector<detail::FileStamp>& changedFiles) {
    std::vector<std::string_view> reloadedFiles;
    for (const detail::FileStamp& changed : changedFiles) {
      // A poll may report one change twice, or a file freed after the snapshot it read.
      const auto watched = watchedFiles_.find(changed.filePart);
      if (watched == watchedFiles_.end() || watched->second.stamp == changed.stamp) {
        continue;
      }
      watched->second.stamp = changed.stamp;
      watchedFilesChanged_ = true;
      reloadedFiles.push_back(changed.filePart);
    }
    if (reloadedFiles.empty()) {
      return;
    }

    // In slot order, so the requests, and the slots their dependencies get, do not depend on the poll's order.
    for (uint32_t slotIndex = 0; slotIndex < slots_.size(); ++slotIndex) {
      const Slot& slot = slots_[slotIndex];
      // A slot with no lease left is freed at the end of this apply point.
      if (!slot.watched || slot.ownerCount + slot.dependencyCount == 0) {
        continue;
      }
      if (std::find(reloadedFiles.begin(), reloadedFiles.end(), filePartOf(slot.path)) == reloadedFiles.end()) {
        continue;
      }
      queueReload(slotIndex);
    }
  }

  void AssetServer::queueReload(uint32_t slotIndex) {
    const Slot& slot = slots_[slotIndex];
    const LoaderEntry* loader = findLoader(slot.path, types_[slot.typeIndex].name);
    loaderThreads_->submit(detail::LoadRequest{requestedLoads_++, UntypedHandle{slotIndex, slot.generation}, slot.path, loader->job, true});
  }

  void AssetServer::watchFile(uint32_t slotIndex, std::optional<uint64_t> stamp) {
    Slot& slot = slots_[slotIndex];
    const auto [watched, inserted] = watchedFiles_.try_emplace(std::string(filePartOf(slot.path)));
    if (inserted) {
      watched->second.stamp = stamp;
    } else if (watched->second.stamp != stamp) {
      // This label read another version than its file's other labels: a poll may already have reloaded them before
      // this one was watched, so no later poll would. When this one is the newer, the reload costs one extra load.
      queueReload(slotIndex);
    }
    ++watched->second.slotCount;
    slot.watched = true;
    watchedFilesChanged_ = true;
  }

  void AssetServer::unwatchFile(Slot& slot) {
    if (!slot.watched) {
      return;
    }
    const auto watched = watchedFiles_.find(filePartOf(slot.path));
    if (--watched->second.slotCount == 0) {
      watchedFiles_.erase(watched);
    }
    slot.watched = false;
    watchedFilesChanged_ = true;
  }

  void AssetServer::releaseDependencies(Slot& slot) {
    for (const UntypedHandle dependency : slot.dependencies) {
      if (dependency.isNull()) {
        continue;
      }
      Slot& dependencySlot = slots_[dependency.slot];
      --dependencySlot.dependencyCount;
      if (dependencySlot.ownerCount == 0 && dependencySlot.dependencyCount == 0) {
        unleasedSlots_.push_back(dependency.slot);
      }
    }
    slot.dependencies.clear();
  }

  void AssetServer::sendDependencyModified(UntypedHandle dependency) {
    // Reloads are rare, so a scan costs less than a reverse index kept up to date on every load.
    for (uint32_t slotIndex = 0; slotIndex < slots_.size(); ++slotIndex) {
      const Slot& parent = slots_[slotIndex];
      if (parent.live && std::find(parent.dependencies.begin(), parent.dependencies.end(), dependency) != parent.dependencies.end()) {
        events_.push_back(AssetEvent{UntypedHandle{slotIndex, parent.generation}, AssetEventKind::DependencyModified});
      }
    }
  }

  void AssetServer::publishWatchedFiles() {
    if (!watchedFilesChanged_ || loaderThreads_ == nullptr) {
      return;
    }

    std::vector<detail::FileStamp> files;
    files.reserve(watchedFiles_.size());
    for (const auto& [filePart, watched] : watchedFiles_) {
      files.push_back(detail::FileStamp{filePart, watched.stamp});
    }
    loaderThreads_->watch(std::move(files));
    watchedFilesChanged_ = false;
  }

  void AssetServer::freeUnleasedSlots() {
    // Freeing a parent drops its dependency leases, which may append its dependencies to the list being walked.
    for (size_t position = 0; position < unleasedSlots_.size(); ++position) {
      const uint32_t slotIndex = unleasedSlots_[position];
      Slot& slot = slots_[slotIndex];
      if (!slot.live || slot.ownerCount != 0 || slot.dependencyCount != 0) {
        continue;
      }

      releaseDependencies(slot);
      unwatchFile(slot);

      const AssetType& type = types_[slot.typeIndex];
      type.erase(type.store, slotIndex);
      slotOfPath_.erase(slot.path);
      slot.path.clear();
      slot.error.clear();
      slot.state = LoadState::NotLoaded;
      slot.live = false;
      slot.generation = nextGeneration(slot.generation);
      freeSlots_.push(slotIndex);
      --liveCount_;
    }
    unleasedSlots_.clear();
  }

  LoadState AssetServer::state(UntypedHandle handle) const {
    return isCurrent(handle) ? slots_[handle.slot].state : LoadState::NotLoaded;
  }

  LoadState AssetServer::stateWithDependencies(UntypedHandle handle) const {
    if (!isCurrent(handle)) {
      return LoadState::NotLoaded;
    }
    if (slots_[handle.slot].dependencies.empty()) {
      return slots_[handle.slot].state;
    }

    // A cycle reads as its members' own states: the visited set stops the walk.
    std::vector<bool> visited(slots_.size(), false);
    std::vector<UntypedHandle> pending{handle};
    bool anyLoading = false;
    bool anyNotLoaded = false;
    while (!pending.empty()) {
      const UntypedHandle current = pending.back();
      pending.pop_back();
      // A null dependency is a path its parent's loader named that could not load (see error()).
      if (current.isNull()) {
        return LoadState::Failed;
      }
      if (visited[current.slot]) {
        continue;
      }
      visited[current.slot] = true;

      const LoadState currentState = state(current);
      if (currentState == LoadState::Failed) {
        return LoadState::Failed;
      }
      anyLoading = anyLoading || currentState == LoadState::Loading;
      anyNotLoaded = anyNotLoaded || currentState == LoadState::NotLoaded;
      if (isCurrent(current)) {
        const std::vector<UntypedHandle>& dependencies = slots_[current.slot].dependencies;
        pending.insert(pending.end(), dependencies.begin(), dependencies.end());
      }
    }

    if (anyLoading) {
      return LoadState::Loading;
    }
    return anyNotLoaded ? LoadState::NotLoaded : LoadState::Loaded;
  }

  std::string_view AssetServer::path(UntypedHandle handle) const {
    return isCurrent(handle) ? std::string_view(slots_[handle.slot].path) : std::string_view();
  }

  std::string_view AssetServer::error(UntypedHandle handle) const {
    return isCurrent(handle) ? std::string_view(slots_[handle.slot].error) : std::string_view();
  }

  uint32_t AssetServer::leaseCount(UntypedHandle handle) const {
    return isCurrent(handle) ? slots_[handle.slot].ownerCount + slots_[handle.slot].dependencyCount : 0;
  }
}
