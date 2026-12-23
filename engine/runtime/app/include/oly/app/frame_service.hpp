#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "oly/app/service.hpp"

namespace oly::app {

  class Engine;

  // The frame resource of a role that has a provider, inserted when the role resolves; a role with none inserts nothing.
  template <class Role>
  struct FrameService {
    Role* implementation;
    std::string_view provider;
  };

  // Builds the provider the game chose. It runs once, when the role resolves, and may return null (nothing to serve).
  template <class Provider>
  using FrameServiceFactory = std::function<std::unique_ptr<Provider>(Engine& engine)>;

  namespace detail {

    struct FrameServiceRole;

    struct FrameServiceProvider {
      std::string name;
      std::function<void(FrameServiceRole& role)> resolve; // runs the factory and inserts the results
    };

    struct FrameServiceRole {
      std::string name;
      std::vector<FrameServiceProvider> providers; // call order, emptied when the role resolves
      std::string chosen; // empty until chooseFrameService
      std::string resolvedProvider; // the name FrameService<Role>::provider points into
      bool resolving = false;
      bool resolved = false;
      void* implementation = nullptr; // null when the role has no provider; set when resolved
    };

    // The providers of each frame role, by name. A role resolves once, to the chosen provider (or the only one), and only that
    // provider's factory runs. The registry owns what the factories built and destroys it in reverse resolution order.
    class FrameServiceRegistry {
     private:
      std::vector<std::unique_ptr<FrameServiceRole>> roles_; // [ServiceKey], null for a role this registry never saw
      std::vector<FrameServiceRole*> creationOrder_;
      std::vector<FrameServiceRole*> resolving_; // the roles whose factories are running, the innermost last
      std::vector<std::unique_ptr<void, void (*)(void*)>> owned_; // resolution order
      bool sealed_ = false; // set when every role was resolved together: no role can be provided to after that

     public:
      FrameServiceRegistry() = default;
      FrameServiceRegistry(const FrameServiceRegistry&) = delete;
      FrameServiceRegistry& operator=(const FrameServiceRegistry&) = delete;
      ~FrameServiceRegistry();

      FrameServiceRole& role(ServiceKey key, std::string_view name);
      void provide(FrameServiceRole& role, std::string_view provider, std::function<void(FrameServiceRole& role)> resolve);
      void choose(FrameServiceRole& role, std::string_view provider);
      void resolve(FrameServiceRole& role);
      void resolveAll();
      void own(void* object, void (*destroy)(void*));
    };

  }

}
