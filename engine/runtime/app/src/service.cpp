#include "oly/app/service.hpp"

#include <algorithm>

#include "oly/core/assert.hpp"

namespace oly::app::detail {
  ServiceKey nextServiceKey() noexcept {
    static ServiceKey next = 0;
    return next++;
  }

  ServiceRole& ServiceRegistry::role(ServiceKey key, std::string_view name, ServiceResolver resolver) {
    if (roles_.size() <= key) {
      roles_.resize(key + 1);
    }

    if (roles_[key] == nullptr) {
      roles_[key] = std::make_unique<ServiceRole>();
      roles_[key]->name = std::string(name);
      roles_[key]->resolver = resolver;
      creationOrder_.push_back(roles_[key].get());
    }

    return *roles_[key];
  }

  void ServiceRegistry::provide(ServiceRole& role, std::string_view provider, void* implementation, void (*destroy)(void*)) {
    OLY_ASSERT(!role.resolved && !sealed_, "provideService: role \"%s\" provider \"%.*s\" provided after the role was resolved (the first service call or frame)", role.name.c_str(), static_cast<int>(provider.size()), provider.data());

    [[maybe_unused]] const bool duplicate = std::any_of(role.providers.begin(), role.providers.end(), [&](const ServiceProvider& existing) { return existing.name == provider; });
    OLY_ASSERT(!duplicate, "provideService: role \"%s\" already provided by \"%.*s\"", role.name.c_str(), static_cast<int>(provider.size()), provider.data());

    role.providers.push_back(ServiceProvider{std::string(provider), std::unique_ptr<void, void (*)(void*)>(implementation, destroy)});
  }

  void ServiceRegistry::choose(ServiceRole& role, std::string_view provider) {
    OLY_ASSERT(!role.resolved && !sealed_, "chooseService: role \"%s\" provider \"%.*s\" chosen after the role was resolved (the first service call or frame)", role.name.c_str(), static_cast<int>(provider.size()), provider.data());

    role.chosen = std::string(provider);
  }

  void ServiceRegistry::resolveAll(ecs::World& world) {
    // Index loop: a resolver never creates a role, but this stays valid if one does.
    for (size_t index = 0; index < creationOrder_.size(); ++index) {
      ServiceRole& role = *creationOrder_[index];

      if (!role.resolved) {
        role.resolver(role, world);
      }
    }

    sealed_ = true;
  }

  size_t pickProviderIndex(std::string_view operation, const std::string& roleName, const std::string& chosen, const std::vector<std::string_view>& names) {
    if (!chosen.empty()) {
      for (size_t index = 0; index < names.size(); ++index) {
        if (names[index] == chosen) {
          return index;
        }
      }

      OLY_ASSERT(false, "%.*s: role \"%s\" has no provider \"%s\" to use as the choice", static_cast<int>(operation.size()), operation.data(), roleName.c_str(), chosen.c_str());

      return NoProvider;
    }

    if (names.size() > 1) {
      [[maybe_unused]] std::string joined;

      for (const std::string_view name : names) {
        joined += joined.empty() ? "" : ", ";
        joined += name;
      }

      OLY_ASSERT(false, "%.*s: role \"%s\" has several providers (%s) and the game chose none", static_cast<int>(operation.size()), operation.data(), roleName.c_str(), joined.c_str());

      return NoProvider;
    }

    return names.empty() ? NoProvider : 0;
  }

  ServiceProvider* pickProvider(ServiceRole& role) {
    std::vector<std::string_view> names;

    for (const ServiceProvider& provider : role.providers) {
      names.push_back(provider.name);
    }

    const size_t index = pickProviderIndex("service", role.name, role.chosen, names);

    return index == NoProvider ? nullptr : &role.providers[index];
  }
}
