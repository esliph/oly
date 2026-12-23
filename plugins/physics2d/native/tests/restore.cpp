#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "collision_fixture.hpp"
#include "components.hpp"
#include "oly/app/system_parameters.hpp"
#include "reflection_table.hpp"

namespace {

  using oly::ecs::Entity;
  using oly::physics2d::Body;
  using oly::physics2d::ContactPair;
  using oly::physics2d::Sensor;

  void declareReflection(oly::app::Engine& engine) {
    engine.declareReflection(reflection_table::table);
  }

  std::function<void(oly::app::Engine&)> restoring(const std::vector<std::byte>& save) {
    return [&save](oly::app::Engine& engine) {
      declareReflection(engine);

      const oly::app::LoadReport report = engine.restore(save);

      REQUIRE_MESSAGE(report.loaded(), report.refusal);
      CHECK(report.droppedTypes.empty());
    };
  }

  Entity spawnMover(CollisionFixture& fixture, float x, float y, float velocityX) {
    const Entity entity = fixture.spawnCircle(x, y, 1.0f);

    fixture.addBody(entity, velocityX, 0.0f);

    return entity;
  }

  std::vector<ContactPair> pairsOf(CollisionFixture& fixture) {
    const std::span<const ContactPair> pairs = fixture.contacts().pairs();
    return std::vector<ContactPair>(pairs.begin(), pairs.end());
  }

  template <class Event>
  std::vector<ContactPair> takeEvents(std::vector<Event>& events) {
    std::vector<ContactPair> pairs;

    for (const Event& event : events) {
      pairs.push_back(ContactPair{event.first, event.second});
    }

    events.clear();

    return pairs;
  }

  struct Sighting {
    std::optional<oly::physics2d::RaycastHit> firstHit;
    bool looked = false;
  };

  void lookAlongX(oly::app::Res<const oly::physics2d::ColliderIndex> colliders, oly::app::Res<Sighting> sighting) {
    if (!sighting->looked) {
      sighting->firstHit = colliders->raycast(oly::shapes2d::Ray{-10.0f, 0.0f, 1.0f, 0.0f}, 100.0f, UINT32_MAX);
      sighting->looked = true;
    }
  }

  void addSighting(oly::app::Engine& engine) {
    engine.world().insertResource(Sighting{});
    engine.addSystem<&lookAlongX>(oly::app::Update{}, "test.lookAlongX");
  }

  // Where the bytes of the contacts start in a save, after their name and their size: the layout version, then the pairs.
  size_t contactBytesOffset(const std::vector<std::byte>& save) {
    constexpr std::string_view name = "physics2d::Contacts";
    const std::span<const std::byte> nameBytes = std::as_bytes(std::span(name));
    const auto found = std::search(save.begin(), save.end(), nameBytes.begin(), nameBytes.end());

    REQUIRE(found != save.end());

    return static_cast<size_t>(found - save.begin()) + name.size() + sizeof(uint32_t);
  }

  // Three circles in a row that touch their neighbours, so the save holds two pairs.
  std::vector<std::byte> saveOfTwoPairs() {
    CollisionFixture fixture(1, declareReflection);

    fixture.spawnCircle(0.0f, 0.0f, 1.0f);
    fixture.spawnCircle(1.5f, 0.0f, 1.0f);
    fixture.spawnCircle(3.0f, 0.0f, 1.0f);

    fixture.step();

    REQUIRE(fixture.contacts().pairs().size() == 2);

    return fixture.engine.save();
  }

  std::vector<std::byte> withContactByteCount(std::vector<std::byte> save, uint32_t byteCount) {
    const size_t offset = contactBytesOffset(save);
    uint32_t savedByteCount = 0;

    std::memcpy(&savedByteCount, save.data() + offset - sizeof savedByteCount, sizeof savedByteCount);

    REQUIRE(byteCount < savedByteCount);

    const auto contacts = save.begin() + static_cast<std::ptrdiff_t>(offset);

    save.erase(contacts + byteCount, contacts + savedByteCount);
    std::memcpy(save.data() + offset - sizeof byteCount, &byteCount, sizeof byteCount);

    return save;
  }

  void checkRefused(const std::vector<std::byte>& save, std::string_view cause) {
    oly::ecs::World world;
    oly::app::Engine engine(world);

    engine.installPlugin<oly::essentials2d::Plugin>();
    engine.installPlugin<oly::physics2d::Plugin>();

    declareReflection(engine);

    const oly::app::LoadReport report = engine.restore(save);

    CHECK_MESSAGE(report.refusal.contains("physics2d::Contacts"), report.refusal);
    CHECK_MESSAGE(report.refusal.contains(cause), report.refusal);

    CHECK(world.resource<oly::physics2d::Contacts>().pairs().empty());
    CHECK(world.slotCount() == 0);
  }

}

TEST_CASE("a restored game has the contacts and the events of the game that was never saved") {
  CollisionFixture original(1, declareReflection);
  const Entity wall = original.spawnCircle(0.0f, 0.0f, 1.0f);
  const Entity resting = spawnMover(original, 1.5f, 0.0f, 0.0f);

  original.spawnCircle(0.0f, 10.0f, 1.0f);

  const Entity crossing = spawnMover(original, -5.0f, 10.0f, 40.0f);

  original.world.add(crossing, Sensor{});

  original.step(3);

  REQUIRE(original.contacts().pairs().size() == 1);
  REQUIRE(original.contacts().touching(wall, resting));

  const std::vector<std::byte> save = original.engine.save();

  original.began.clear();
  original.ended.clear();

  CollisionFixture restored(1, restoring(save));

  CHECK(pairsOf(restored) == pairsOf(original));

  size_t beganCount = 0;
  size_t endedCount = 0;

  for (int step = 1; step <= 10; ++step) {
    CAPTURE(step);

    original.step();
    restored.step();

    const std::vector<ContactPair> began = takeEvents(original.began);
    const std::vector<ContactPair> ended = takeEvents(original.ended);

    beganCount += began.size();
    endedCount += ended.size();

    CHECK(takeEvents(restored.began) == began);
    CHECK(takeEvents(restored.ended) == ended);

    CHECK(pairsOf(restored) == pairsOf(original));

    CHECK(restored.position(resting).x == original.position(resting).x);
    CHECK(restored.position(crossing).x == original.position(crossing).x);

    CHECK_INVARIANTS(restored.world);
  }

  CHECK(beganCount == 1);
  CHECK(endedCount == 1);
}

TEST_CASE("a pair that separates in the first step after a restore emits ContactEnded") {
  CollisionFixture original(1, declareReflection);
  const Entity wall = original.spawnCircle(0.0f, 0.0f, 1.0f);
  const Entity mover = spawnMover(original, 1.5f, 0.0f, 0.0f);

  original.step();

  original.world.get<Body>(mover) = Body{600.0f, 0.0f};

  const std::vector<std::byte> save = original.engine.save();

  CollisionFixture restored(1, restoring(save));

  restored.step();

  CHECK(restored.began.empty());
  CHECK(takeEvents(restored.ended) == std::vector<ContactPair>{ContactPair{wall, mover}});
  CHECK(restored.contacts().pairs().empty());

  CHECK_INVARIANTS(restored.world);
}

TEST_CASE("a pair whose entity was destroyed after the last detection ends in the first step after a restore") {
  CollisionFixture original(1, declareReflection);
  const Entity first = original.spawnCircle(0.0f, 0.0f, 1.0f);
  const Entity second = original.spawnCircle(0.5f, 0.0f, 1.0f);

  original.step();

  original.world.destroy(second);

  const std::vector<std::byte> save = original.engine.save();
  CollisionFixture restored(1, restoring(save));
  const Entity recycled = restored.spawnCircle(0.5f, 0.0f, 1.0f);

  REQUIRE(recycled.index == second.index);

  restored.step();

  CHECK_FALSE(restored.world.isAlive(second));
  CHECK(takeEvents(restored.ended) == std::vector<ContactPair>{ContactPair{first, second}});
  CHECK(takeEvents(restored.began) == std::vector<ContactPair>{ContactPair{first, recycled}});

  CHECK_INVARIANTS(restored.world);
}

TEST_CASE("a pair that began to overlap after the last detection emits ContactBegan after a restore") {
  CollisionFixture original(1, declareReflection);
  const Entity first = original.spawnCircle(0.0f, 0.0f, 1.0f);
  const Entity second = original.spawnCircle(5.0f, 0.0f, 1.0f);

  original.step();

  REQUIRE(original.contacts().pairs().empty());

  original.world.get<oly::essentials2d::Position>(second).x = 1.5f;

  const std::vector<std::byte> save = original.engine.save();
  CollisionFixture restored(1, restoring(save));

  restored.step();

  CHECK(takeEvents(restored.began) == std::vector<ContactPair>{ContactPair{first, second}});
  CHECK(restored.ended.empty());

  CHECK_INVARIANTS(restored.world);
}

TEST_CASE("a new game with overlapping colliders emits ContactBegan on its first step and not before") {
  CollisionFixture fixture(1, [](oly::app::Engine& engine) {
    engine.world().spawn(oly::essentials2d::Position{0.0f, 0.0f}, oly::shapes2d::CircleShape{oly::shapes2d::Circle{1.0f}}, AcceptAll);
    engine.world().spawn(oly::essentials2d::Position{1.0f, 0.0f}, oly::shapes2d::CircleShape{oly::shapes2d::Circle{1.0f}}, AcceptAll);
  });

  CHECK(fixture.began.empty());
  CHECK(fixture.contacts().pairs().empty());

  fixture.step();

  CHECK(fixture.began.size() == 1);
  CHECK(fixture.ended.empty());

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a raycast in Update of the first step of a new game hits") {
  CollisionFixture fixture(1, [](oly::app::Engine& engine) {
    engine.world().spawn(oly::essentials2d::Position{5.0f, 0.0f}, oly::shapes2d::CircleShape{oly::shapes2d::Circle{1.0f}}, AcceptAll);
    addSighting(engine);
  });

  fixture.step();

  const std::optional<oly::physics2d::RaycastHit> hit = fixture.world.resource<Sighting>().firstHit;

  REQUIRE(hit.has_value());
  CHECK(hit->distance == doctest::Approx(14.0f));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a raycast in Update of the first step after a restore hits the saved pose") {
  CollisionFixture original(1, declareReflection);
  const Entity mover = spawnMover(original, 0.0f, 0.0f, 60.0f);

  original.step();

  const std::vector<std::byte> save = original.engine.save();

  CollisionFixture restored(1, [&save](oly::app::Engine& engine) {
    restoring(save)(engine);
    addSighting(engine);
  });

  restored.step();

  const std::optional<oly::physics2d::RaycastHit> hit = restored.world.resource<Sighting>().firstHit;

  REQUIRE(hit.has_value());
  CHECK(hit->entity == mover);
  CHECK(hit->distance == doctest::Approx(10.0f));

  CHECK_INVARIANTS(restored.world);
}

TEST_CASE("saved contacts that are not a whole number of pairs refuse the save") {
  const std::vector<std::byte> save = withContactByteCount(saveOfTwoPairs(), sizeof(uint32_t) + 2 * sizeof(ContactPair) - 1);

  checkRefused(save, "31 bytes");
}

TEST_CASE("saved contacts too short for the layout version refuse the save") {
  for (const uint32_t byteCount : {0u, 1u, 3u}) {
    CAPTURE(byteCount);

    checkRefused(withContactByteCount(saveOfTwoPairs(), byteCount), "too few for the layout version");
  }
}

TEST_CASE("saved contacts of another layout version refuse the save") {
  std::vector<std::byte> save = saveOfTwoPairs();
  const size_t offset = contactBytesOffset(save);

  for (const uint32_t version : {0u, 2u, 4000000000u}) {
    CAPTURE(version);

    std::memcpy(save.data() + offset, &version, sizeof version);

    checkRefused(save, "layout version " + std::to_string(version));
  }
}

TEST_CASE("saved contacts out of order refuse the save") {
  const std::vector<std::byte> save = saveOfTwoPairs();
  const size_t offset = contactBytesOffset(save) + sizeof(uint32_t);
  ContactPair pairs[2];
  std::memcpy(pairs, save.data() + offset, sizeof pairs);

  const ContactPair swapped[2] = {pairs[1], pairs[0]};
  const ContactPair repeated[2] = {pairs[0], pairs[0]};
  const ContactPair reversed[2] = {pairs[0], ContactPair{pairs[1].second, pairs[1].first}};

  for (const auto* broken : {&swapped, &repeated, &reversed}) {
    std::vector<std::byte> brokenSave = save;
    std::memcpy(brokenSave.data() + offset, *broken, sizeof *broken);

    checkRefused(brokenSave, "pair 1 is out of order");
  }
}
