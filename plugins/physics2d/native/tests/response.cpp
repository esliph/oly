#include <doctest/doctest.h>

#include <cmath>
#include <initializer_list>
#include <numbers>

#include "collision_fixture.hpp"
#include "components.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/ecs/diagnostics.hpp"

namespace {

  using oly::app::Lookup;
  using oly::app::Query;
  using oly::app::Res;
  using oly::app::UpdateAfter;
  using oly::ecs::Entity;
  using oly::essentials2d::Parent;
  using oly::essentials2d::Position;
  using oly::essentials2d::WorldTransform;
  using oly::physics2d::Body;
  using oly::physics2d::ColliderSettings;
  using oly::physics2d::Sensor;

  constexpr float Slop = 0.01f;

  void checkNear(float actual, float expected) {
    CHECK(actual == doctest::Approx(expected).epsilon(1e-4));
  }

  struct Snapshot {
    Position position{};
    Body body{};
    WorldTransform world{};
    WorldTransform childWorld{};
  };

  struct Observed {
    Entity body;
    Entity child;
    Snapshot seen;
  };

  Snapshot capture(const Observed& observed, const Lookup<const Position>& positions, const Lookup<const Body>& bodies, const Lookup<const WorldTransform>& worlds) {
    return Snapshot{positions.get(observed.body), bodies.get(observed.body), worlds.get(observed.body), worlds.get(observed.child)};
  }

  void observeInUpdateAfter(Res<Observed> observed, Lookup<const Position> positions, Lookup<const Body> bodies, Lookup<const WorldTransform> worlds) {
    observed->seen = capture(*observed, positions, bodies, worlds);
  }

  void observeInHandler(oly::app::HandlerContext& context) {
    Observed& observed = *static_cast<Observed*>(context.userData());

    observed.seen = Snapshot{context.get<const Position>(observed.body), context.get<const Body>(observed.body), context.get<const WorldTransform>(observed.body), context.get<const WorldTransform>(observed.child)};
  }

  struct ChangedCount {
    uint32_t rows = 0;
  };

  void countChangedTransforms(Query<const WorldTransform, oly::ecs::Changed<WorldTransform>> changed, Res<ChangedCount> count) {
    count->rows = 0;
    changed.each([&count](const WorldTransform&) { ++count->rows; });
  }

}

TEST_CASE("a body stops at a wall and keeps its tangential velocity") {
  CollisionFixture fixture;
  const Entity wall = fixture.spawnBox(0.0f, 0.0f, 1.0f, 10.0f);
  Entity body = oly::ecs::NullEntity;

  SUBCASE("circle") {
    body = fixture.spawnCircle(2.5f, 0.0f, 1.0f);
  }

  SUBCASE("box") {
    body = fixture.spawnBox(2.5f, 0.0f, 1.0f, 1.0f);
  }

  SUBCASE("capsule") {
    body = fixture.spawnCapsule(2.5f, 0.0f, 0.5f, 0.5f);
  }

  fixture.addBody(body, -60.0f, 30.0f);

  fixture.step();

  checkNear(fixture.position(body).x, 2.0f - Slop);
  checkNear(fixture.position(body).y, 0.5f);

  checkNear(fixture.velocity(body).velocityX, 0.0f);
  checkNear(fixture.velocity(body).velocityY, 30.0f);

  CHECK(fixture.contacts().touching(wall, body));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a capsule wall and a circle wall block a circle body") {
  CollisionFixture fixture;
  Entity wall = oly::ecs::NullEntity;
  float velocityY = 0.0f;

  SUBCASE("capsule wall") {
    wall = fixture.spawnCapsule(0.0f, 0.0f, 10.0f, 1.0f, std::numbers::pi_v<float> / 2);
    velocityY = 30.0f;
  }

  SUBCASE("circle wall") {
    wall = fixture.spawnCircle(0.0f, 0.0f, 1.0f);
  }

  const Entity body = fixture.spawnCircle(2.5f, 0.0f, 1.0f);

  fixture.addBody(body, -60.0f, velocityY);

  fixture.step();

  checkNear(fixture.position(body).x, 2.0f - Slop);
  checkNear(fixture.velocity(body).velocityX, 0.0f);

  CHECK(fixture.contacts().touching(wall, body));
}

TEST_CASE("two bodies share the correction and their normal velocity") {
  CollisionFixture fixture;
  const Entity left = fixture.spawnCircle(0.0f, 0.0f, 1.0f);
  const Entity right = fixture.spawnCircle(2.5f, 0.0f, 1.0f);

  fixture.addBody(left, 60.0f, 10.0f);
  fixture.addBody(right, -30.0f, 10.0f);

  fixture.step();

  checkNear(fixture.position(left).x, 1.0f - 0.495f);
  checkNear(fixture.position(right).x, 2.0f + 0.495f);

  checkNear(fixture.velocity(left).velocityX, 15.0f);
  checkNear(fixture.velocity(left).velocityY, 10.0f);
  checkNear(fixture.velocity(right).velocityX, 15.0f);
  checkNear(fixture.velocity(right).velocityY, 10.0f);

  CHECK(fixture.contacts().touching(left, right));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("bodies that separate keep their velocity") {
  CollisionFixture fixture;
  const Entity left = fixture.spawnCircle(0.0f, 0.0f, 1.0f);
  const Entity right = fixture.spawnCircle(1.0f, 0.0f, 1.0f);

  fixture.addBody(left, -6.0f, 0.0f);
  fixture.addBody(right, 6.0f, 0.0f);

  fixture.step();

  checkNear(fixture.position(right).x - fixture.position(left).x, 2.0f - Slop);

  checkNear(fixture.velocity(left).velocityX, -6.0f);
  checkNear(fixture.velocity(right).velocityX, 6.0f);
}

TEST_CASE("only a Body without Parent moves") {
  CollisionFixture fixture;

  SUBCASE("two overlapping colliders with no Body") {
    const Entity first = fixture.spawnCircle(0.0f, 0.0f, 1.0f);
    const Entity second = fixture.spawnCircle(1.0f, 0.0f, 1.0f);

    fixture.step();

    checkNear(fixture.position(first).x, 0.0f);
    checkNear(fixture.position(second).x, 1.0f);

    CHECK(fixture.contacts().touching(first, second));
  }

  SUBCASE("a body with a Parent") {
    fixture.spawnBox(0.0f, 0.0f, 1.0f, 10.0f);

    const Entity anchor = fixture.world.spawn(Position{100.0f, 0.0f});
    const Entity body = fixture.spawnCircle(-98.5f, 0.0f, 1.0f);

    fixture.addBody(body, 0.0f, 0.0f);
    fixture.world.add(body, Parent{anchor});

    fixture.step();

    checkNear(fixture.position(body).x, -98.5f);
    checkNear(fixture.position(anchor).x, 100.0f);
  }

  SUBCASE("a free body over a child collider") {
    const Entity anchor = fixture.world.spawn(Position{0.0f, 0.0f});
    const Entity child = fixture.spawnCircle(0.0f, 0.0f, 1.0f);

    fixture.world.add(child, Parent{anchor});

    const Entity body = fixture.spawnCircle(1.5f, 0.0f, 1.0f);

    fixture.addBody(body, 0.0f, 0.0f);

    fixture.step();

    checkNear(fixture.position(body).x, 2.0f - Slop);
    checkNear(fixture.position(child).x, 0.0f);
    checkNear(fixture.position(anchor).x, 0.0f);
  }
}

TEST_CASE("a sensor reports and blocks nothing") {
  CollisionFixture fixture;
  const Entity wall = fixture.spawnBox(0.0f, 0.0f, 1.0f, 10.0f);
  const Entity body = fixture.spawnCircle(2.5f, 0.0f, 1.0f);

  fixture.addBody(body, -60.0f, 0.0f);

  SUBCASE("on the wall") {
    fixture.world.add(wall, Sensor{});
  }

  SUBCASE("on the body") {
    fixture.world.add(body, Sensor{});
  }

  fixture.step();

  checkNear(fixture.position(body).x, 1.5f);
  checkNear(fixture.velocity(body).velocityX, -60.0f);

  CHECK(fixture.contacts().touching(wall, body));
  CHECK(fixture.began.size() == 1);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("Sensor added and removed at run time is obeyed in the next step") {
  CollisionFixture fixture;
  const Entity wall = fixture.spawnBox(0.0f, 0.0f, 1.0f, 10.0f);
  const Entity body = fixture.spawnCircle(2.0f - Slop, 0.0f, 1.0f);

  fixture.addBody(body, -30.0f, 0.0f);
  fixture.world.add(wall, Sensor{});

  fixture.step();

  checkNear(fixture.position(body).x, 1.5f - Slop);

  fixture.world.remove<Sensor>(wall);
  fixture.world.get<Body>(body) = Body{-30.0f, 0.0f};

  fixture.step();

  checkNear(fixture.position(body).x, 2.0f - Slop);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a pair refused by the masks is not corrected") {
  CollisionFixture fixture;

  fixture.spawnBox(0.0f, 0.0f, 1.0f, 10.0f, 0.0f, oly::physics2d::Collider{2, 2});

  const Entity body = fixture.spawnCircle(1.5f, 0.0f, 1.0f, oly::physics2d::Collider{1, 1});

  fixture.addBody(body, 0.0f, 0.0f);

  fixture.step();

  checkNear(fixture.position(body).x, 1.5f);

  CHECK(fixture.contacts().pairs().empty());
}

TEST_CASE("a collider without Body moved by the game pushes a body") {
  CollisionFixture fixture;
  const Entity wall = fixture.spawnBox(0.0f, 0.0f, 1.0f, 10.0f);
  const Entity body = fixture.spawnCircle(2.2f, 0.0f, 1.0f);

  fixture.addBody(body, 0.0f, 0.0f);
  fixture.world.get<Position>(wall).x = 1.5f;

  fixture.step();

  checkNear(fixture.position(body).x, 3.5f - Slop);
  checkNear(fixture.velocity(body).velocityX, 0.0f);

  checkNear(fixture.position(wall).x, 1.5f);
}

TEST_CASE("a body in an inner corner ends outside both walls") {
  CollisionFixture fixture;

  fixture.spawnBox(-1.0f, 0.0f, 1.0f, 10.0f);
  fixture.spawnBox(0.0f, -1.0f, 10.0f, 1.0f);

  const Entity body = fixture.spawnBox(1.2f, 1.2f, 1.0f, 1.0f);

  fixture.addBody(body, -60.0f, -60.0f);

  fixture.step();

  checkNear(fixture.position(body).x, 1.0f - Slop);
  checkNear(fixture.position(body).y, 1.0f - Slop);
  checkNear(fixture.velocity(body).velocityX, 0.0f);
  checkNear(fixture.velocity(body).velocityY, 0.0f);
}

TEST_CASE("a body with a solid child collider does not drift") {
  CollisionFixture fixture;
  const Entity body = fixture.spawnCircle(0.0f, 0.0f, 1.0f);

  fixture.addBody(body, 0.0f, 0.0f);

  const Entity child = fixture.spawnCircle(0.5f, 0.0f, 1.0f);

  fixture.world.add(child, Parent{body});

  fixture.step(60);

  CHECK(fixture.position(body).x == 0.0f);
  CHECK(fixture.position(body).y == 0.0f);
  CHECK(fixture.contacts().touching(body, child));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a body fully inside a thick wall leaves by the shortest side") {
  CollisionFixture fixture;

  fixture.spawnBox(0.0f, 0.0f, 10.0f, 10.0f);

  const Entity body = fixture.spawnCircle(7.0f, 0.0f, 1.0f);

  fixture.addBody(body, 0.0f, 0.0f);

  fixture.step();

  checkNear(fixture.position(body).x, 11.0f - Slop);
  checkNear(fixture.position(body).y, 0.0f);
}

TEST_CASE("bodies at the same position separate") {
  CollisionFixture fixture;
  const Entity first = fixture.spawnCircle(5.0f, 5.0f, 1.0f);
  const Entity second = fixture.spawnCircle(5.0f, 5.0f, 1.0f);

  fixture.addBody(first, 0.0f, 0.0f);
  fixture.addBody(second, 0.0f, 0.0f);

  fixture.step();

  const float deltaX = fixture.position(second).x - fixture.position(first).x;
  const float deltaY = fixture.position(second).y - fixture.position(first).y;

  CHECK(std::isfinite(fixture.position(first).x));
  CHECK(std::isfinite(fixture.position(second).y));
  checkNear(std::sqrt(deltaX * deltaX + deltaY * deltaY), 2.0f - Slop);
}

TEST_CASE("a slop of zero leaves the body touching") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().penetrationSlop = 0.0f;
  fixture.spawnBox(0.0f, 0.0f, 1.0f, 10.0f);

  const Entity body = fixture.spawnCircle(2.5f, 0.0f, 1.0f);

  fixture.addBody(body, -60.0f, 0.0f);

  for (int step = 0; step < 10; ++step) {
    fixture.world.get<Body>(body) = Body{-60.0f, 0.0f};

    fixture.step();

    checkNear(fixture.position(body).x, 2.0f);
  }
}

TEST_CASE("UpdateAfter and a ContactBegan handler see the corrected state") {
  Observed handlerSeen{};
  CollisionFixture fixture(1, [&handlerSeen](oly::app::Engine& engine) {
    engine.world().insertResource(Observed{});
    engine.addSystem<&observeInUpdateAfter>(UpdateAfter{}, "test.observeInUpdateAfter");
    engine.on<oly::physics2d::ContactBegan>("test.observeInHandler", observeInHandler, &handlerSeen);
  });

  fixture.spawnBox(0.0f, 0.0f, 1.0f, 10.0f);

  const Entity body = fixture.spawnCircle(2.5f, 0.0f, 1.0f);

  fixture.addBody(body, -60.0f, 0.0f);

  const Entity child = fixture.world.spawn(Position{0.0f, 3.0f}, Parent{body});

  fixture.world.resource<Observed>() = Observed{body, child, {}};
  handlerSeen = Observed{body, child, {}};

  fixture.step();

  const Observed& observed = fixture.world.resource<Observed>();

  for (const Snapshot* snapshot : std::initializer_list<const Snapshot*>{&observed.seen, &handlerSeen.seen}) {
    checkNear(snapshot->position.x, 2.0f - Slop);
    checkNear(snapshot->body.velocityX, 0.0f);
    checkNear(snapshot->world.x, 2.0f - Slop);
    checkNear(snapshot->childWorld.x, 2.0f - Slop);
    checkNear(snapshot->childWorld.y, snapshot->world.y + 3.0f);
  }
}

TEST_CASE("nothing is marked as changed in a world at rest") {
  CollisionFixture fixture(1, [](oly::app::Engine& engine) {
    engine.world().insertResource(ChangedCount{});
    engine.addSystem<&countChangedTransforms>(UpdateAfter{}, "test.countChangedTransforms");
  });

  fixture.spawnCircle(0.0f, 0.0f, 1.0f);

  const Entity sensor = fixture.spawnCircle(1.0f, 0.0f, 1.0f);

  fixture.world.add(sensor, Sensor{});
  fixture.spawnBox(0.5f, 0.0f, 1.0f, 1.0f);

  const Entity root = fixture.world.spawn(Position{20.0f, 0.0f});

  fixture.world.spawn(Position{1.0f, 0.0f}, Parent{root});

  fixture.step();

  for (int step = 0; step < 5; ++step) {
    fixture.step();

    CHECK(fixture.world.resource<ChangedCount>().rows == 0);
  }
}

TEST_CASE("the default slop is inserted") {
  CollisionFixture fixture;

  fixture.step();

  CHECK(fixture.world.resource<ColliderSettings>().penetrationSlop == oly::physics2d::DefaultPenetrationSlop);
}
