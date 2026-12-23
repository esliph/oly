#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/essentials3d/plugin.hpp"
#include "oly/essentials3d/schema.generated.hpp"

namespace oly::essentials3d {

  namespace {

    // The Parent components are the true state; the index and its order are derived from them, and a restore runs no observer.
    void rebuildHierarchy(app::Query<const Parent> parents, app::Res<detail::Hierarchy> hierarchy) {
      hierarchy->children.clear();
      hierarchy->slots.clear();
      hierarchy->order.clear();
      hierarchy->orderDirty = true;

      parents.each([&](ecs::Entity entity, const Parent& parent) {
        std::vector<ecs::Entity>& siblings = hierarchy->children[detail::Hierarchy::keyOf(parent.entity)];

        hierarchy->slots[detail::Hierarchy::keyOf(entity)] = static_cast<uint32_t>(siblings.size());
        siblings.push_back(entity);
      });
    }

  }

  void detail::addRebuild(app::Engine& engine) {
    engine.addSystem<&rebuildHierarchy>(app::RebuildDerived{}, "rebuildHierarchy");
  }

}
