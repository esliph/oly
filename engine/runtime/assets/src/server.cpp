#include "oly/assets/server.hpp"

#include <algorithm>
#include <utility>

#include "loader_threads.hpp"
#include "oly/core/assert.hpp"

namespace oly::assets {
  namespace {
    std::string_view extensionOf(std::string_view path) {
      const std::string_view filePart = path.substr(0, path.find('#'));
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
      const std::string_view registeredName = types_[entry.typeIndex].name;
      OLY_ASSERT(entry.extension != extension, "registerLoader extension=%.*s type=%.*s: the extension is already registered for type %.*s", int(extension.size()), extension.data(), int(type.name.size()), type.name.data(), int(registeredName.size()), registeredName.data());
    }

    const auto knownType = std::find_if(types_.begin(), types_.end(), [&](const AssetType& candidate) { return candidate.stableId == type.stableId; });
    const uint32_t typeIndex = static_cast<uint32_t>(knownType - types_.begin());
    if (knownType == types_.end()) {
      types_.push_back(type);
    }
    loaders_.push_back(LoaderEntry{std::string(extension), typeIndex, job});
  }

  UntypedHandle AssetServer::loadUntyped(std::string_view path, std::string_view typeName) {
    const auto known = slotOfPath_.find(path);
    if (known != slotOfPath_.end()) {
      const Slot& slot = slots_[known->second];
      const std::string_view loadedName = types_[slot.typeIndex].name;
      OLY_ASSERT(loadedName == typeName, "load path=%.*s type=%.*s: the path is loaded as type %.*s", int(path.size()), path.data(), int(typeName.size()), typeName.data(), int(loadedName.size()), loadedName.data());
      const UntypedHandle handle{known->second, slot.generation};
      stagedLeases_.push_back(LeaseChange{handle, +1});
      return handle;
    }

    const std::string_view extension = extensionOf(path);
    const auto loader = std::find_if(loaders_.begin(), loaders_.end(), [&](const LoaderEntry& entry) { return entry.extension == extension && types_[entry.typeIndex].name == typeName; });
    OLY_ASSERT(loader != loaders_.end(), "load path=%.*s type=%.*s: no loader for the extension \"%.*s\" and this type", int(path.size()), path.data(), int(typeName.size()), typeName.data(), int(extension.size()), extension.data());

    if (source_ == nullptr) {
      source_ = resolveSource_ ? resolveSource_() : nullptr;
      OLY_ASSERT(source_ != nullptr, "load path=%.*s type=%.*s: no asset source", int(path.size()), path.data(), int(typeName.size()), typeName.data());
    }
    if (loaderThreads_ == nullptr) {
      loaderThreads_ = std::make_unique<detail::LoaderThreads>(config_.loaderThreads, *source_);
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
    slot.typeIndex = loader->typeIndex;
    slot.state = LoadState::Loading;
    slot.live = true;
    slotOfPath_.emplace(slot.path, slotIndex);
    ++liveCount_;

    const UntypedHandle handle{slotIndex, slot.generation};
    loaderThreads_->submit(detail::LoadRequest{requestedLoads_++, handle, slot.path, loader->job});
    stagedLeases_.push_back(LeaseChange{handle, +1});
    return handle;
  }

  bool AssetServer::isCurrent(UntypedHandle handle) const noexcept {
    return handle.slot < slots_.size() && slots_[handle.slot].live && slots_[handle.slot].generation == handle.generation;
  }

  void AssetServer::stage(UntypedHandle handle, int32_t delta, const char* operation) {
    OLY_ASSERT(isCurrent(handle), "%s handle=%u:%u: stale handle, its asset was freed", operation, handle.slot, handle.generation);
    stagedLeases_.push_back(LeaseChange{handle, delta});
  }

  void AssetServer::acquire(UntypedHandle handle) {
    stage(handle, +1, "acquire");
  }

  void AssetServer::release(UntypedHandle handle) {
    stage(handle, -1, "release");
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
    Slot& slot = slots_[handle.slot];
    const int64_t count = int64_t(slot.ownerCount) + change.delta;
    const std::string_view typeName = types_[slot.typeIndex].name;
    OLY_ASSERT(count >= 0, "applyLeases handle=%u:%u path=%s type=%.*s: release below 0 (count %u, delta %d)", handle.slot, handle.generation, slot.path.c_str(), int(typeName.size()), typeName.data(), slot.ownerCount, change.delta);

    slot.ownerCount = static_cast<uint32_t>(count);
    if (slot.ownerCount == 0 && slot.dependencyCount == 0) {
      unleasedSlots_.push_back(handle.slot);
    }
  }

  void AssetServer::update() {
    applyLeases({});
    events_.clear();

    if (loaderThreads_ != nullptr) {
      std::vector<detail::LoadResult> results = loaderThreads_->collect(config_.deterministic);
      // Threads finish in any order; the request order keeps the events the same in every run.
      std::sort(results.begin(), results.end(), [](const detail::LoadResult& left, const detail::LoadResult& right) { return left.sequence < right.sequence; });
      receivedLoads_ += results.size();

      for (detail::LoadResult& result : results) {
        // A result whose asset was released, or whose slot was reused, is destroyed with `result`.
        if (!isCurrent(result.handle)) {
          continue;
        }
        Slot& slot = slots_[result.handle.slot];
        if (slot.ownerCount == 0 && slot.dependencyCount == 0) {
          continue;
        }

        if (result.succeeded) {
          const AssetType& type = types_[slot.typeIndex];
          type.place(type.store, result.handle, result.asset.release());
          slot.state = LoadState::Loaded;
          events_.push_back(AssetEvent{result.handle, AssetEventKind::Loaded});
        } else {
          slot.state = LoadState::Failed;
          slot.error = std::move(result.error);
          events_.push_back(AssetEvent{result.handle, AssetEventKind::Failed});
        }
      }
    }

    freeUnleasedSlots();
  }

  void AssetServer::freeUnleasedSlots() {
    std::sort(unleasedSlots_.begin(), unleasedSlots_.end());
    unleasedSlots_.erase(std::unique(unleasedSlots_.begin(), unleasedSlots_.end()), unleasedSlots_.end());

    for (const uint32_t slotIndex : unleasedSlots_) {
      Slot& slot = slots_[slotIndex];
      if (!slot.live || slot.ownerCount != 0 || slot.dependencyCount != 0) {
        continue;
      }

      const AssetType& type = types_[slot.typeIndex];
      type.erase(type.store, slotIndex);
      slotOfPath_.erase(slot.path);
      slot.path.clear();
      slot.error.clear();
      slot.dependencies.clear();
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
