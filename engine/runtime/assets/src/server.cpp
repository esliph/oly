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
    const UntypedHandle handle = slotOf(path, typeName, "load");
    stagedLeases_.push_back(LeaseChange{handle, +1});
    return handle;
  }

  UntypedHandle AssetServer::slotOf(std::string_view path, std::string_view typeName, const char* operation) {
    const auto known = slotOfPath_.find(path);
    if (known != slotOfPath_.end()) {
      const Slot& slot = slots_[known->second];
      const std::string_view loadedName = types_[slot.typeIndex].name;
      OLY_ASSERT(loadedName == typeName, "%s path=%.*s type=%.*s: the path is loaded as type %.*s", operation, int(path.size()), path.data(), int(typeName.size()), typeName.data(), int(loadedName.size()), loadedName.data());
      return UntypedHandle{known->second, slot.generation};
    }

    const std::string_view extension = extensionOf(path);
    const auto loader = std::find_if(loaders_.begin(), loaders_.end(), [&](const LoaderEntry& entry) { return entry.extension == extension && types_[entry.typeIndex].name == typeName; });
    OLY_ASSERT(loader != loaders_.end(), "%s path=%.*s type=%.*s: no loader for the extension \"%.*s\" and this type", operation, int(path.size()), path.data(), int(typeName.size()), typeName.data(), int(extension.size()), extension.data());

    if (source_ == nullptr) {
      source_ = resolveSource_ ? resolveSource_() : nullptr;
      OLY_ASSERT(source_ != nullptr, "%s path=%.*s type=%.*s: no asset source", operation, int(path.size()), path.data(), int(typeName.size()), typeName.data());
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
    return handle;
  }

  void AssetServer::loadDependencies(uint32_t parentSlot, std::span<const detail::DependencyRequest> requests) {
    for (const detail::DependencyRequest& request : requests) {
      // slotOf may grow slots_, so no reference into it is held across the call.
      const UntypedHandle handle = slotOf(request.path, request.typeName, "dependOn");
      ++slots_[handle.slot].dependencyCount;
      slots_[parentSlot].dependencies.push_back(handle);
    }
  }

  UntypedHandle AssetServer::dependencyUntyped(UntypedHandle parent, uint32_t index, std::string_view typeName) const {
    OLY_ASSERT(isCurrent(parent), "dependency handle=%u:%u index=%u type=%.*s: stale parent handle", parent.slot, parent.generation, index, int(typeName.size()), typeName.data());
    const Slot& slot = slots_[parent.slot];
    OLY_ASSERT(index < slot.dependencies.size(), "dependency handle=%u:%u path=%s index=%u type=%.*s: the parent has %zu dependencies (they exist once it is loaded)", parent.slot, parent.generation, slot.path.c_str(), index, int(typeName.size()), typeName.data(), slot.dependencies.size());
    const UntypedHandle handle = slot.dependencies[index];
    const std::string_view dependencyName = types_[slots_[handle.slot].typeIndex].name;
    OLY_ASSERT(dependencyName == typeName, "dependency handle=%u:%u path=%s index=%u type=%.*s: the dependency %s is of type %.*s", parent.slot, parent.generation, slot.path.c_str(), index, int(typeName.size()), typeName.data(), slots_[handle.slot].path.c_str(), int(dependencyName.size()), dependencyName.data());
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
      std::vector<const detail::LoadResult*> parents;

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
          if (!result.dependencies.empty()) {
            parents.push_back(&result);
          }
        } else {
          slot.state = LoadState::Failed;
          slot.error = std::move(result.error);
          events_.push_back(AssetEvent{result.handle, AssetEventKind::Failed});
        }
      }

      // Slots are given in (parent slot, index) order, so they depend only on which results this apply point takes.
      std::sort(parents.begin(), parents.end(), [](const detail::LoadResult* left, const detail::LoadResult* right) { return left->handle.slot < right->handle.slot; });
      for (const detail::LoadResult* parent : parents) {
        loadDependencies(parent->handle.slot, parent->dependencies);
      }
    }

    freeUnleasedSlots();
  }

  void AssetServer::freeUnleasedSlots() {
    // Freeing a parent drops its dependency leases, which may append its dependencies to the list being walked.
    for (size_t position = 0; position < unleasedSlots_.size(); ++position) {
      const uint32_t slotIndex = unleasedSlots_[position];
      Slot& slot = slots_[slotIndex];
      if (!slot.live || slot.ownerCount != 0 || slot.dependencyCount != 0) {
        continue;
      }

      for (const UntypedHandle dependency : slot.dependencies) {
        Slot& dependencySlot = slots_[dependency.slot];
        --dependencySlot.dependencyCount;
        if (dependencySlot.ownerCount == 0 && dependencySlot.dependencyCount == 0) {
          unleasedSlots_.push_back(dependency.slot);
        }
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
