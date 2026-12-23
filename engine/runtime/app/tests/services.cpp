#include <doctest/doctest.h>

#include <memory>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/plugin.hpp"
#include "oly/app/service.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/core/assert.hpp"

using oly::app::Access;
using oly::app::Conflict;
using oly::app::ConflictKind;
using oly::app::Engine;
using oly::app::Plugin;
using oly::app::Res;
using oly::app::Service;
using oly::app::Update;

namespace {

  struct Greeter {
    virtual ~Greeter() = default;

    virtual int greet() const = 0;
  };

  struct PlainGreeter : Greeter {
    int greet() const override {
      return 1;
    }
  };

  struct LoudGreeter : Greeter {
    int greet() const override {
      return 2;
    }
  };

  struct Unprovided {};

  struct PlainPlugin : Plugin {
    void install(Engine& engine) override {
      engine.provideService<Greeter>("plain", std::make_unique<PlainGreeter>());
    }
  };

  struct LoudPlugin : Plugin {
    void install(Engine& engine) override {
      engine.provideService<Greeter>("loud", std::make_unique<LoudGreeter>());
    }
  };

  struct Heard {
    int greeting = 0;
    std::string_view provider;
  };

  void listen(Res<const Service<Greeter>> greeter, Res<Heard> heard) {
    heard->greeting = greeter->get().greet();
    heard->provider = greeter->provider();
  }

  void retune(Res<Service<Greeter>>) {}

  void overhear(Res<const Service<Greeter>>) {}

  static_assert(std::is_same_v<decltype(std::declval<const Service<Greeter>&>().get()), const Greeter&>);
  static_assert(std::is_same_v<decltype(std::declval<Service<Greeter>&>().get()), Greeter&>);

  // A copy or a move of a const Service would give its mutable role back.
  static_assert(!std::is_copy_constructible_v<Service<Greeter>>);
  static_assert(!std::is_copy_assignable_v<Service<Greeter>>);
  static_assert(!std::is_constructible_v<Service<Greeter>, const Service<Greeter>&&>);
  static_assert(!std::is_assignable_v<Service<Greeter>&, const Service<Greeter>&&>);
  static_assert(std::is_nothrow_move_constructible_v<Service<Greeter>>);
  static_assert(std::is_nothrow_move_assignable_v<Service<Greeter>>);

  template <auto Function>
  Access accessOf() {
    Access access;

    oly::app::systemDescriptor<Function>().declare(access);

    return access;
  }

}

TEST_CASE("one provider is used without a choice") {
  oly::ecs::World world;
  Engine engine(world);

  engine.provideService<Greeter>("plain", std::make_unique<PlainGreeter>());

  Greeter* greeter = engine.service<Greeter>();

  REQUIRE(greeter != nullptr);
  CHECK(world.resource<Service<Greeter>>().provider() == "plain");
}

TEST_CASE("the chosen provider wins whatever the install order") {
  oly::ecs::World world;
  Engine engine(world);

  engine.provideService<Greeter>("loud", std::make_unique<LoudGreeter>());
  engine.provideService<Greeter>("plain", std::make_unique<PlainGreeter>());
  engine.chooseService<Greeter>("plain");

  engine.frame(0.0);

  CHECK(world.resource<Service<Greeter>>().provider() == "plain");
  CHECK(world.resource<Service<Greeter>>().get().greet() == 1);
}

TEST_CASE("a role with no provider resolves to nullptr and inserts no resource") {
  oly::ecs::World world;
  Engine engine(world);

  Unprovided* implementation = engine.service<Unprovided>();

  CHECK(implementation == nullptr);
  CHECK(world.tryResource<Service<Unprovided>>() == nullptr);
}

TEST_CASE("two plugins that provide one role resolve to the game's choice in both install orders") {
  SUBCASE("plain first") {
    oly::ecs::World world;
    Engine engine(world);

    engine.installPlugin<PlainPlugin>();
    engine.installPlugin<LoudPlugin>();
    engine.chooseService<Greeter>("loud");

    CHECK(engine.service<Greeter>()->greet() == 2);
  }

  SUBCASE("loud first") {
    oly::ecs::World world;
    Engine engine(world);

    engine.installPlugin<LoudPlugin>();
    engine.installPlugin<PlainPlugin>();
    engine.chooseService<Greeter>("loud");

    CHECK(engine.service<Greeter>()->greet() == 2);
  }
}

TEST_CASE("a system reads the service resource of its role") {
  oly::ecs::World world;
  Engine engine(world);

  world.insertResource(Heard());
  engine.provideService<Greeter>("loud", std::make_unique<LoudGreeter>());
  engine.addSystem<&listen>(Update{}, "listen");

  engine.frame(0.0);
  engine.frame(1.0);

  CHECK(world.resource<Heard>().greeting == 2);
  CHECK(world.resource<Heard>().provider == "loud");

  CHECK_INVARIANTS(world);
}

TEST_CASE("a system that takes a mutable service conflicts with every other reader of it") {
  const auto conflictsWithRetune = [](const Access& other) {
    const std::vector<Conflict> conflicts = oly::app::conflictsBetween(accessOf<&retune>(), other);

    return conflicts.size() == 1 && conflicts[0].kind == ConflictKind::Resource && conflicts[0].id == oly::ecs::resourceId<Service<Greeter>>();
  };

  CHECK(conflictsWithRetune(accessOf<&retune>()));
  CHECK(conflictsWithRetune(accessOf<&listen>()));
}

TEST_CASE("two systems that only read a service do not conflict") {
  CHECK(oly::app::conflictsBetween(accessOf<&overhear>(), accessOf<&overhear>()).empty());
}

#if !OLY_ENABLE_ASSERTS
TEST_CASE("with several providers and no choice the role stays unresolved, whatever the install order") {
  oly::ecs::World world;
  Engine engine(world);

  engine.provideService<Greeter>("loud", std::make_unique<LoudGreeter>());
  engine.provideService<Greeter>("plain", std::make_unique<PlainGreeter>());

  Greeter* greeter = engine.service<Greeter>();

  CHECK(greeter == nullptr);
}
#endif
