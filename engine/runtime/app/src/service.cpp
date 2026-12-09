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

  ServiceProvider* pickProvider(ServiceRole& role) {
    if (!role.chosen.empty()) {
      for (ServiceProvider& provider : role.providers) {
        if (provider.name == role.chosen) {
          return &provider;
        }
      }

      OLY_ASSERT(false, "service: role \"%s\" has no provider \"%s\" to use as the choice", role.name.c_str(), role.chosen.c_str());

      return nullptr;
    }

    if (role.providers.size() > 1) {
      [[maybe_unused]] std::string names;

      for (const ServiceProvider& provider : role.providers) {
        names += names.empty() ? "" : ", ";
        names += provider.name;
      }

      OLY_ASSERT(false, "service: role \"%s\" has several providers (%s) and the game chose none", role.name.c_str(), names.c_str());

      return nullptr;
    }

    return role.providers.empty() ? nullptr : &role.providers.front();
  }
}
