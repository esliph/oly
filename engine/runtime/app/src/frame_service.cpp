#include "oly/app/frame_service.hpp"

#include <algorithm>

#include "oly/core/assert.hpp"

namespace oly::app::detail {
  FrameServiceRegistry::~FrameServiceRegistry() {
    while (!owned_.empty()) {
      owned_.pop_back();
    }
  }

  FrameServiceRole& FrameServiceRegistry::role(ServiceKey key, std::string_view name) {
    if (roles_.size() <= key) {
      roles_.resize(key + 1);
    }

    if (roles_[key] == nullptr) {
      roles_[key] = std::make_unique<FrameServiceRole>();
      roles_[key]->name = std::string(name);
      creationOrder_.push_back(roles_[key].get());
    }

    return *roles_[key];
  }

  void FrameServiceRegistry::provide(FrameServiceRole& role, std::string_view provider, std::function<void(FrameServiceRole& role)> resolve) {
    OLY_ASSERT(!role.resolved && !sealed_, "provideFrameService: role \"%s\" provider \"%.*s\" provided after the role was resolved (the first frameService call or frame)", role.name.c_str(), static_cast<int>(provider.size()), provider.data());

    [[maybe_unused]] const bool duplicate = std::any_of(role.providers.begin(), role.providers.end(), [&](const FrameServiceProvider& existing) { return existing.name == provider; });
    OLY_ASSERT(!duplicate, "provideFrameService: role \"%s\" already provided by \"%.*s\"", role.name.c_str(), static_cast<int>(provider.size()), provider.data());

    role.providers.push_back(FrameServiceProvider{std::string(provider), std::move(resolve)});
  }

  void FrameServiceRegistry::choose(FrameServiceRole& role, std::string_view provider) {
    OLY_ASSERT(!role.resolved && !sealed_, "chooseFrameService: role \"%s\" provider \"%.*s\" chosen after the role was resolved (the first frameService call or frame)", role.name.c_str(), static_cast<int>(provider.size()), provider.data());

    role.chosen = std::string(provider);
  }

  void FrameServiceRegistry::resolve(FrameServiceRole& role) {
    OLY_ASSERT(!role.resolving, "frameService: cycle between role \"%s\" and role \"%s\": a factory of \"%s\" asked for the role that is resolving", role.name.c_str(), resolving_.back()->name.c_str(), resolving_.back()->name.c_str());

    // A factory that throws leaves the role unresolved, so a later call tries again.
    struct Resolving {
      FrameServiceRegistry& registry;
      FrameServiceRole& role;

      Resolving(FrameServiceRegistry& registry, FrameServiceRole& role)
        : registry(registry),
          role(role) {
        role.resolving = true;
        registry.resolving_.push_back(&role);
      }

      ~Resolving() {
        role.resolving = false;
        registry.resolving_.pop_back();
      }
    } guard(*this, role);

    std::vector<std::string_view> names;

    for (const FrameServiceProvider& provider : role.providers) {
      names.push_back(provider.name);
    }

    const size_t index = pickProviderIndex("frameService", role.name, role.chosen, names);

    if (index != NoProvider) {
      role.resolvedProvider = role.providers[index].name;
      role.providers[index].resolve(role);
    }

    role.providers.clear();
    role.resolved = true;
  }

  void FrameServiceRegistry::resolveAll() {
    // Index loop: a factory may create a role by asking for it.
    for (size_t index = 0; index < creationOrder_.size(); ++index) {
      FrameServiceRole& role = *creationOrder_[index];

      if (!role.resolved) {
        resolve(role);
      }
    }

    sealed_ = true;
  }

  void FrameServiceRegistry::own(void* object, void (*destroy)(void*)) {
    owned_.emplace_back(object, destroy);
  }
}
