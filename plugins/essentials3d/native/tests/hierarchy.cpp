#include <doctest/doctest.h>

#include <array>
#include <cstring>
#include <numbers>
#include <string>
#include <vector>

#include "components.hpp"
#include "fixture.hpp"
#include "oly/app/machine.hpp"
#include "oly/app/state_context.hpp"
#include "oly/ecs/command_buffer.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/ecs/snapshot.hpp"

using oly::ecs::Entity;
using oly::essentials3d::HasChildren;

#define CHECK_HIERARCHY(fixture)                                                                    \
  do {                                                                                              \
    std::string hierarchyWhy_;                                                                      \
    CHECK_MESSAGE((fixture).plugin.checkHierarchy((fixture).world, &hierarchyWhy_), hierarchyWhy_); \
    CHECK_INVARIANTS((fixture).world);                                                              \
  } while (0)

namespace {
  struct Family {
    Entity grandparent;
    Entity parent;
    Entity child;
  };

  void spawnScopedParent(oly::app::StateContext& context) {
    *static_cast<Entity*>(context.userData()) = context.spawn(oly::essentials3d::Position{0, 0, 0});
  }

  Family spawnFamily(Fixture& fixture) {
    Family family;
    family.grandparent = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0});
    family.parent = fixture.world.spawn(oly::essentials3d::Position{1, 0, 0}, oly::essentials3d::Parent{family.grandparent});
    family.child = fixture.world.spawn(oly::essentials3d::Position{2, 0, 0}, oly::essentials3d::Parent{family.parent});
    return family;
  }
}

namespace hierarchy_machines {
  struct Flow {};
}

namespace oly::app {
  template <>
  struct MachineDefinition<hierarchy_machines::Flow> {
    static constexpr std::string_view qualifiedName = "hierarchy::flow";
    static constexpr std::array<std::string_view, 2> states = {"hierarchy::playing", "hierarchy::menu"};
  };
}

namespace {
  const oly::app::Machine flow = oly::app::machineOf<hierarchy_machines::Flow>();
}

TEST_CASE("re-parenting keeps the local values and moves the entity in the world") {
  Fixture fixture;
  const Entity first = fixture.world.spawn(oly::essentials3d::Position{10, 0, 0});
  const Entity second = fixture.world.spawn(oly::essentials3d::Position{100, 0, 0});
  const Entity child = fixture.world.spawn(oly::essentials3d::Position{1, 2, 0}, oly::essentials3d::Parent{first});
  fixture.step();
  CHECK(fixture.world.get<oly::essentials3d::WorldTransform>(child).x == doctest::Approx(11));

  fixture.world.add(child, oly::essentials3d::Parent{second});
  fixture.step();

  CHECK(fixture.world.get<oly::essentials3d::Position>(child).x == doctest::Approx(1));
  CHECK(fixture.world.get<oly::essentials3d::Position>(child).y == doctest::Approx(2));
  CHECK(fixture.world.get<oly::essentials3d::WorldTransform>(child).x == doctest::Approx(101));
  CHECK_FALSE(fixture.world.has<HasChildren>(first));
  CHECK(fixture.world.has<HasChildren>(second));
  CHECK_HIERARCHY(fixture);
}

TEST_CASE("removing Parent makes the entity a root with its local values") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials3d::Position{10, 0, 0});
  const Entity child = fixture.world.spawn(oly::essentials3d::Position{1, 2, 0}, oly::essentials3d::Parent{parent});
  fixture.step();

  fixture.world.remove<oly::essentials3d::Parent>(child);
  fixture.step();

  CHECK(fixture.world.get<oly::essentials3d::Position>(child).x == doctest::Approx(1));
  CHECK(fixture.world.get<oly::essentials3d::WorldTransform>(child).x == doctest::Approx(1));
  CHECK(fixture.world.get<oly::essentials3d::WorldTransform>(child).y == doctest::Approx(2));
  CHECK_HIERARCHY(fixture);
}

TEST_CASE("the last child leaving removes the parent's marker") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0});
  const Entity first = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0}, oly::essentials3d::Parent{parent});
  const Entity second = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0}, oly::essentials3d::Parent{parent});
  CHECK(fixture.world.has<HasChildren>(parent));

  fixture.world.remove<oly::essentials3d::Parent>(first);
  CHECK(fixture.world.has<HasChildren>(parent));
  fixture.world.remove<oly::essentials3d::Parent>(second);

  CHECK_FALSE(fixture.world.has<HasChildren>(parent));
  CHECK_HIERARCHY(fixture);
}

TEST_CASE("destroying a parent destroys its descendants (direct destroy)") {
  Fixture fixture;
  const Family family = spawnFamily(fixture);
  const Entity sibling = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0}, oly::essentials3d::Parent{family.grandparent});

  fixture.world.destroy(family.grandparent);

  CHECK_FALSE(fixture.world.isAlive(family.parent));
  CHECK_FALSE(fixture.world.isAlive(family.child));
  CHECK_FALSE(fixture.world.isAlive(sibling));
  CHECK_HIERARCHY(fixture);
}

TEST_CASE("destroying a parent destroys its descendants (CommandBuffer)") {
  Fixture fixture;
  const Family family = spawnFamily(fixture);
  oly::ecs::CommandBuffer commands = fixture.world.commands();

  commands.destroy(family.parent);
  fixture.world.flush(commands);

  CHECK(fixture.world.isAlive(family.grandparent));
  CHECK_FALSE(fixture.world.isAlive(family.parent));
  CHECK_FALSE(fixture.world.isAlive(family.child));
  CHECK_FALSE(fixture.world.has<HasChildren>(family.grandparent));
  CHECK_HIERARCHY(fixture);
}

TEST_CASE("destroying a parent destroys its descendants (state scope cleanup)") {
  Fixture fixture;
  fixture.engine.declareMachine(flow);
  const oly::app::State playing{flow.id, 0};
  const oly::app::State menu{flow.id, 1};
  Entity parent = oly::ecs::NullEntity;
  fixture.engine.onEnter(playing, "spawnParent", spawnScopedParent, &parent);
  fixture.engine.requestState(playing);
  fixture.step();
  fixture.world.addById(parent, oly::app::machineScopeTag(flow), nullptr);
  const Entity child = fixture.world.spawn(oly::essentials3d::Position{1, 0, 0}, oly::essentials3d::Parent{parent});
  const Entity grandchild = fixture.world.spawn(oly::essentials3d::Position{1, 0, 0}, oly::essentials3d::Parent{child});

  fixture.engine.requestState(menu);
  fixture.step();

  CHECK_FALSE(fixture.world.isAlive(parent));
  CHECK_FALSE(fixture.world.isAlive(child));
  CHECK_FALSE(fixture.world.isAlive(grandchild));
  CHECK_HIERARCHY(fixture);
}

TEST_CASE("a parent spawned in the same buffer as its child is valid") {
  Fixture fixture;
  oly::ecs::CommandBuffer commands = fixture.world.commands();
  const Entity parent = commands.spawn();
  commands.add(parent, oly::essentials3d::Position{5, 0, 0});
  const Entity child = commands.spawn();
  commands.add(child, oly::essentials3d::Position{1, 0, 0});
  commands.add(child, oly::essentials3d::Parent{parent});

  fixture.world.flush(commands);
  fixture.step();

  CHECK(fixture.world.get<oly::essentials3d::WorldTransform>(child).x == doctest::Approx(6));
  CHECK_HIERARCHY(fixture);
}

TEST_CASE("checkHierarchy reports a Parent written through get") {
  Fixture fixture;
  const Entity first = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0});
  const Entity second = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0});
  const Entity child = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0}, oly::essentials3d::Parent{first});

  fixture.world.get<oly::essentials3d::Parent>(child).entity = second;

  CHECK_FALSE(fixture.plugin.checkHierarchy(fixture.world));
}

TEST_CASE("checkHierarchy does not mark Parent as changed") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0});
  const Entity child = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0}, oly::essentials3d::Parent{parent});
  fixture.step();
  const auto before = fixture.world.changeTickOf<oly::essentials3d::Parent>(child);

  CHECK_HIERARCHY(fixture);

  CHECK(fixture.world.changeTickOf<oly::essentials3d::Parent>(child) == before);
}

TEST_CASE("after the Engine is destroyed, the World keeps working without the plugin's observers") {
  oly::ecs::World world;
  Entity parent;
  {
    oly::app::Engine engine(world);
    engine.installPlugin<oly::essentials3d::Plugin>();
    parent = world.spawn(oly::essentials3d::Position{0, 0, 0});
    world.spawn(oly::essentials3d::Position{0, 0, 0}, oly::essentials3d::Parent{parent});
  }

  const Entity orphan = world.spawn(oly::essentials3d::Position{0, 0, 0}, oly::essentials3d::Parent{parent});
  world.destroy(parent);

  CHECK(world.isAlive(orphan));
  CHECK_INVARIANTS(world);
}

TEST_CASE("removing Parent from a child whose Parent was written through get leaves the index of the other parent intact") {
  Fixture fixture;
  const Entity first = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0});
  const Entity second = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0});
  const Entity wrongChild = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0}, oly::essentials3d::Parent{first});
  const Entity rightChild = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0}, oly::essentials3d::Parent{second});
  fixture.world.get<oly::essentials3d::Parent>(wrongChild).entity = second;

  fixture.world.remove<oly::essentials3d::Parent>(wrongChild);

  CHECK(fixture.world.has<HasChildren>(second));
  CHECK(fixture.world.get<oly::essentials3d::Parent>(rightChild).entity == second);
}

TEST_CASE("removing children in any order keeps the index consistent") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0});
  std::vector<Entity> children;

  for (uint32_t index = 0; index < 8; ++index) {
    children.push_back(fixture.world.spawn(oly::essentials3d::Position{static_cast<float>(index), 0, 0}, oly::essentials3d::Parent{parent}));
  }

  for (const uint32_t index : {3u, 0u, 7u, 4u}) {
    fixture.world.remove<oly::essentials3d::Parent>(children[index]);
    CHECK_HIERARCHY(fixture);
  }
  fixture.world.destroy(children[1]);
  CHECK_HIERARCHY(fixture);
  fixture.step();

  CHECK(fixture.world.get<oly::essentials3d::WorldTransform>(children[2]).x == doctest::Approx(2));
  CHECK(fixture.world.get<oly::essentials3d::WorldTransform>(children[5]).x == doctest::Approx(5));
  CHECK(fixture.world.get<oly::essentials3d::WorldTransform>(children[6]).x == doctest::Approx(6));
}

TEST_CASE("re-parenting inside a CommandBuffer moves the child and fixes both parents' markers") {
  Fixture fixture;
  const Entity first = fixture.world.spawn(oly::essentials3d::Position{10, 0, 0});
  const Entity second = fixture.world.spawn(oly::essentials3d::Position{100, 0, 0});
  const Entity child = fixture.world.spawn(oly::essentials3d::Position{1, 0, 0}, oly::essentials3d::Parent{first});
  oly::ecs::CommandBuffer commands = fixture.world.commands();

  commands.add(child, oly::essentials3d::Parent{second});
  fixture.world.flush(commands);
  fixture.step();

  CHECK_FALSE(fixture.world.has<HasChildren>(first));
  CHECK(fixture.world.has<HasChildren>(second));
  CHECK(fixture.world.get<oly::essentials3d::WorldTransform>(child).x == doctest::Approx(101));
  CHECK_HIERARCHY(fixture);
}

TEST_CASE("two children added to the same parent in one flush are both indexed") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials3d::Position{5, 0, 0});
  const Entity first = fixture.world.spawn(oly::essentials3d::Position{1, 0, 0});
  const Entity second = fixture.world.spawn(oly::essentials3d::Position{2, 0, 0});
  oly::ecs::CommandBuffer commands = fixture.world.commands();

  commands.add(first, oly::essentials3d::Parent{parent});
  commands.add(second, oly::essentials3d::Parent{parent});
  fixture.world.flush(commands);
  fixture.step();

  CHECK(fixture.world.get<oly::essentials3d::WorldTransform>(first).x == doctest::Approx(6));
  CHECK(fixture.world.get<oly::essentials3d::WorldTransform>(second).x == doctest::Approx(7));
  CHECK_HIERARCHY(fixture);
}

TEST_CASE("destroying a parent destroys its children in ascending index order") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0});
  const std::array<Entity, 4> children = {
    fixture.world.spawn(oly::essentials3d::Position{1, 0, 0}),
    fixture.world.spawn(oly::essentials3d::Position{2, 0, 0}),
    fixture.world.spawn(oly::essentials3d::Position{3, 0, 0}),
    fixture.world.spawn(oly::essentials3d::Position{4, 0, 0})};

  for (const size_t index : {2, 0, 3, 1}) {
    fixture.world.add(children[index], oly::essentials3d::Parent{parent});
  }

  fixture.world.destroy(parent);
  fixture.step();

  for (size_t index = children.size(); index-- > 0;) {
    CHECK(fixture.world.spawn().index == children[index].index);
  }

  CHECK_HIERARCHY(fixture);
}

namespace {
  struct Tree {
    Entity parent;
    std::array<Entity, 4> children;
  };

  Tree spawnTree(Fixture& fixture) {
    Tree tree;
    tree.parent = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0});

    for (size_t index = 0; index < tree.children.size(); ++index) {
      tree.children[index] = fixture.world.spawn(oly::essentials3d::Position{static_cast<float>(index + 1), 0, 0});
    }

    for (const size_t index : {2, 0, 3, 1}) {
      fixture.world.add(tree.children[index], oly::essentials3d::Parent{tree.parent});
    }

    return tree;
  }

  void restoreInto(Fixture& source, Fixture& target) {
    target.world.restore(source.world.image());
  }

  bool sameWorldTransform(Fixture& left, Fixture& right, Entity entity) {
    const oly::essentials3d::WorldTransform& leftValue = left.world.get<oly::essentials3d::WorldTransform>(entity);
    const oly::essentials3d::WorldTransform& rightValue = right.world.get<oly::essentials3d::WorldTransform>(entity);

    return std::memcmp(&leftValue, &rightValue, sizeof(oly::essentials3d::WorldTransform)) == 0;
  }
}

TEST_CASE("a restored hierarchy passes checkHierarchy") {
  Fixture source;
  spawnTree(source);
  source.step();
  Fixture target;

  restoreInto(source, target);
  target.step();

  CHECK_HIERARCHY(target);
}

TEST_CASE("a restored world propagates WorldTransform like the saved one") {
  Fixture source;
  const Tree tree = spawnTree(source);
  source.step();
  Fixture target;
  restoreInto(source, target);
  target.step();

  for (Fixture* fixture : {&source, &target}) {
    fixture->world.get<oly::essentials3d::Position>(tree.parent).x = 7;
    fixture->step();
    fixture->step();
  }

  for (const Entity child : tree.children) {
    CHECK(sameWorldTransform(source, target, child));
  }

  CHECK(target.world.get<oly::essentials3d::WorldTransform>(tree.children[0]).x == doctest::Approx(8));
  CHECK_HIERARCHY(target);
}

TEST_CASE("destroying a restored parent frees the same slots as the uninterrupted run") {
  Fixture source;
  const Tree tree = spawnTree(source);
  source.step();
  Fixture target;
  restoreInto(source, target);
  target.step();

  for (Fixture* fixture : {&source, &target}) {
    fixture->world.destroy(tree.parent);
    fixture->step();
  }

  for (size_t spawned = 0; spawned < tree.children.size(); ++spawned) {
    CHECK(source.world.spawn() == target.world.spawn());
  }

  CHECK_HIERARCHY(source);
  CHECK_HIERARCHY(target);
}
