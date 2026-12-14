#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "oly/core/type_name.hpp"
#include "oly/ecs/world.hpp"

namespace oly::app {
  using ServiceKey = uint32_t;

  // The World resource of a role that has a provider, inserted when the role resolves; a role with none inserts nothing.
  template <class Role>
  struct Service {
    Role* implementation;
    std::string_view provider;
  };

  namespace detail {
    ServiceKey nextServiceKey() noexcept;
  }

  // Dense per process, like pluginKey.
  template <class Role>
  ServiceKey serviceKey() noexcept {
    static const ServiceKey key = detail::nextServiceKey();
    return key;
  }

  namespace detail {
    struct ServiceProvider {
      std::string name;
      std::unique_ptr<void, void (*)(void*)> implementation;
    };

    struct ServiceRole;

    using ServiceResolver = void (*)(ServiceRole& role, ecs::World& world);

    struct ServiceRole {
      std::string name;
      ServiceResolver resolver;
      std::vector<ServiceProvider> providers; // call order
      std::string chosen; // empty until chooseService
      bool resolved = false;
      void* implementation = nullptr; // null when the role has no provider; set when resolved
    };

    // The providers of each role, by name. A role resolves once, to the chosen provider, or to the only one when none was chosen.
    class ServiceRegistry {
     private:
      std::vector<std::unique_ptr<ServiceRole>> roles_; // [ServiceKey], null for a role this registry never saw
      std::vector<ServiceRole*> creationOrder_;
      bool sealed_ = false; // set when every role was resolved together: no role can be provided to after that

     public:
      ServiceRole& role(ServiceKey key, std::string_view name, ServiceResolver resolver);
      void provide(ServiceRole& role, std::string_view provider, void* implementation, void (*destroy)(void*));
      void choose(ServiceRole& role, std::string_view provider);
      void resolveAll(ecs::World& world);
    };

    constexpr size_t NoProvider = static_cast<size_t>(-1);

    // The index in `names` of the provider a role resolves to: the chosen one, or the only one when none was chosen; NoProvider when
    // the role has none. Asserts when the choice is missing or absent. `operation` prefixes the message, so both registries share the rule.
    size_t pickProviderIndex(std::string_view operation, const std::string& roleName, const std::string& chosen, const std::vector<std::string_view>& names);

    // The provider the role resolves to; null when it has none. Asserts when the choice is missing or absent.
    ServiceProvider* pickProvider(ServiceRole& role);

    template <class Role>
    void resolveRole(ServiceRole& role, ecs::World& world) {
      ServiceProvider* picked = pickProvider(role);
      role.resolved = true;

      if (picked == nullptr) {
        return;
      }

      role.implementation = picked->implementation.get();
      // A second Engine over the same World (each native Engine provides the "file" asset source) keeps the first one's resource.
      if (world.tryResource<Service<Role>>() == nullptr) {
        world.insertResource(Service<Role>{static_cast<Role*>(role.implementation), picked->name});
      }
    }
  }
}
